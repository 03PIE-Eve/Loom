/** @file live_update.cpp
 * @brief 在三件预装插件全部运行时，从桌面公开的审阅和安装入口验证普通业务包的换代与恢复。
 */
#include "live_update.hpp"
#include "document.hpp"
#include "enhancement.hpp"
#include "provider.hpp"
#include "workbench.hpp"
#include "workspace_extension_contract.hpp"
#include <plugin_runtime/loader/qt_file.hpp>
#include <plugin_runtime/module/manager.hpp>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QVariant>
#include <algorithm>
#include <iostream>
#include <stdexcept>

#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x))                                                                                                      \
            throw std::runtime_error(std::string(#x) + " at " + std::to_string(__LINE__));                             \
    } while (false)

namespace plugin_runtime::workbench {
namespace {
using namespace sample;
using ui::ExtensionAction;
constexpr auto identity = "org.loom.test.provider";
constexpr auto editorId = "org.loom.test.document";
constexpr auto bridgeId = "org.loom.test.enhancement";

/** @brief 只从父进程复制到临时安装目录的归档取包。 */
QString archive(int version, const QString& name = "provider")
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("%1-%2.pluginpkg").arg(name).arg(version));
}

/** @brief 等待真实异步结算，包括预期中的拒绝。 */
template <class T> auto settled(const Task<T>& task)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!task.isReady()) {
        CHECK(elapsed.elapsed() < 10000);
        QTest::qWait(5);
    }
    return task.tryResult();
}

/** @brief 保留宿主返回的失败阶段和原因。 */
template <class T> auto wait(const Task<T>& task)
{
    const auto result = settled(task);
    if (!result->hasValue())
        throw std::runtime_error(result->error().phase + " " + result->error().message);
    return result;
}

/** @brief 交叉检查安装索引、运行登记、已映射 DLL 摘要、活跃实例和实际工厂进入顺序。 */
Context running(Workbench& host, int version, const QString& trace)
{
    const auto expected = extensions::Catalog::preview(archive(version)).value();
    CHECK(expected.moduleId == identity && expected.version == QString::number(version) + ".0.0");
    CHECK(expected.lifecycle == "replaceWhenIdle");
    const auto controls = host.extensionControls();
    const auto inventory = controls->list().value();
    const auto item = std::find_if(inventory.begin(), inventory.end(), [](const auto& entry) {
        return entry.id == identity;
    });
    CHECK(item != inventory.end() && item->packageHash == expected.packageHash && item->version == expected.version);
    CHECK(item->instances == 1 && !item->pending && !item->missing && item->enablement == ui::ExtensionEnablement::Enabled);
    const auto sources = controls->outputSources().value();
    const auto source = std::find_if(sources.begin(), sources.end(), [](const auto& entry) {
        return entry.moduleId == identity;
    });
    CHECK(source != sources.end() && source->pluginId == identity && source->moduleVersion == expected.version.toStdString());
    const auto images = module::ModuleManager{}.snapshot().value();
    CHECK(std::any_of(images.begin(), images.end(), [&](const auto& image) {
        return image.generation == source->generation && image.role == module::GenerationRole::Current &&
               image.manifest.moduleId == identity && image.manifest.moduleVersion == source->moduleVersion &&
               image.manifest.sha256 == expected.sha256.toStdString();
    }));
    const auto snapshot = host.lifecycle()->inspect(identity).value();
    CHECK(snapshot.generation == source->generation && snapshot.runtime == source->runtime);
    CHECK(snapshot.running == host::Running::Active && snapshot.runningVersion == source->moduleVersion);
    CHECK(snapshot.installedHash == expected.packageHash.toStdString() && !snapshot.nextVersion);
    int response = 0;
    const auto provider = host.kernel->services().find<Provider>(providerKey).value();
    CHECK(provider.withService([&](const Provider& service) { response = service.version(); }).hasValue());
    CHECK(response == version);
    const auto state = host.kernel->snapshot().value();
    const auto row = std::find_if(state.instances.begin(), state.instances.end(), [&](const auto& instance) {
        return instance.runtime == source->runtime && instance.state == InstanceState::Active;
    });
    CHECK(row != state.instances.end());
    CHECK(QCoreApplication::instance()->property("loom.test.live.activations").toString() == trace);
    const auto context = wait(host.kernel->findInstance(row->instance).value().whenActiveAfter())->value();
    const auto origin = host.kernel->services().find<module::OriginLookup>({module::workspaceOriginService}).value();
    CHECK(origin.withService([&](const module::OriginLookup& lookup) {
        const auto actual = lookup(context);
        CHECK(actual && actual->moduleId == identity && actual->pluginId == identity);
        CHECK(actual->runtime == source->runtime && actual->generation == source->generation);
    }).hasValue());
    return context;
}
/** @brief 通过宿主回执确认实际受理、终态和可追溯的操作编号。 */
host::OperationSnapshot complete(Workbench& host, const Task<void>& task, host::Action action, bool success = true)
{
    const auto active = host.activeOperation();
    if (!active) wait(task);
    CHECK(active && active->request.action == action && active->phase == host::Phase::Waiting);
    const auto id = active->id;
    const auto receipt = host.lifecycle()->completion(id).value();
    if (success) wait(task);
    else CHECK(!settled(task)->hasValue());
    CHECK(receipt.isReady() && receipt.tryResult()->hasValue() == success && !host.activeOperation());
    const auto final = host.lifecycle()->observe(id).value();
    CHECK(final.phase == (success ? host::Phase::Applied : host::Phase::Failed));
    CHECK(final.request.action == action && !host.lifecycle()->cancel(id).hasValue());
    return final;
}

/** @brief 同一服务引用贯穿全部阶段，同时核对核内实例和未落盘的最新草稿。 */
void edit(Workbench& host, const ServiceRef<Document>& document, const InstanceSnapshot& original,
          const Task<void>& job, QString& draft)
{
    const auto snapshot = host.lifecycle()->inspect(editorId).value();
    CHECK(snapshot.instances.size() == 1 && snapshot.instances.front().instance == original.instance);
    CHECK(snapshot.instances.front().epoch == original.epoch && !job.isReady());
    CHECK(document.withService([&](Document& current) {
        CHECK(current.draft == draft);
        current.draft = draft += '+';
    }).hasValue());
}

/** @brief 不通过工厂跟踪记录推断增强结果，每次都调用真实服务。 */
ServiceRef<Enhancement> enhanced(Workbench& host, const QString& draft, int version)
{
    CHECK(QTest::qWaitFor([&] { return host.kernel->services().find<Enhancement>(enhancementKey).hasValue(); }, 3000));
    const auto service = host.kernel->services().find<Enhancement>(enhancementKey).value();
    QString response;
    CHECK(service.withService([&](const Enhancement& active) { response = active.render(); }).hasValue());
    CHECK(response == draft + "@" + QString::number(version));
    return service;
}

/** @brief 在 A 的同一驻留映像上先重建成功，再注入激活失败并通过管理器恢复。 */
std::pair<ui::ExtensionPreview, ui::ExtensionPreview> installEnhancement(Workbench& host)
{
    const auto controls = host.extensionControls();
    const auto first = wait(controls->preview(archive(1)))->value();
    CHECK(first.item.id == identity && first.installedHash.isEmpty() && first.impactFingerprint.isEmpty());
    complete(host, controls->installReviewed(first), host::Action::Install);
    const auto original = running(host, 1, "1");
    const auto prior = original.identity().value();
    const auto generation = host.lifecycle()->inspect(identity).value().generation;
    complete(host, controls->apply(ExtensionAction::Recreate, identity, {}, first.sha256), host::Action::Recreate);
    const auto initial = running(host, 1, "11");
    CHECK(!original.identity().hasValue() && initial.identity().value().instance != prior.instance);
    CHECK(host.lifecycle()->inspect(identity).value().generation == generation);
    const auto provider = host.kernel->services().find<Provider>(providerKey).value();
    CHECK(provider.withService([](const Provider& current) { current.rejectNext(); }).hasValue());
    complete(host, controls->apply(ExtensionAction::Recreate, identity, {}, first.sha256), host::Action::Recreate, false);
    const auto failed = host.lifecycle()->inspect(identity).value();
    CHECK(failed.running == host::Running::Failed && !failed.runningVersion && !failed.diagnostics.empty());
    CHECK(!provider.withService([](const Provider&) {}).hasValue() && !initial.identity().hasValue());
    const auto bridge = wait(controls->preview(archive(1, "enhancement")))->value();
    complete(host, controls->installReviewed(bridge), host::Action::Install);
    // 安装消费者不能隐式重试故障提供者，只有显式恢复才使双方重新提供服务。
    CHECK(host.lifecycle()->inspect(identity).value().canRecover);
    CHECK(!host.kernel->services().find<Enhancement>(enhancementKey).hasValue());
    complete(host, controls->apply(ExtensionAction::Recover, identity, {}, first.sha256), host::Action::Recover);
    running(host, 1, "1111");
    CHECK(host.lifecycle()->inspect(identity).value().generation == generation);
    return {first, bridge};
}

/** @brief 对同一预编译 B 只改变工作台契约。管理器必须在审阅阶段拒绝，不能启动工厂或改写工作区。 */
void rejectIncompatiblePackage(Workbench& host, const Context& a)
{
    const auto path = archive(2, "incompatible");
    const auto wrong = extensions::Catalog::preview(path).value();
    const auto valid = extensions::Catalog::preview(archive(2)).value();
    CHECK(wrong.moduleId == identity && wrong.version == valid.version && wrong.sha256 == valid.sha256);
    CHECK(wrong.workbenchVersion == valid.workbenchVersion && wrong.workbenchContract != valid.workbenchContract);
    const auto session = host.session;
    const auto before = session->snapshot().value();
    CHECK(before.store.baseline && before.store.baseline->version.exists);
    const auto file = QString::fromStdString(before.store.baseline->version.path);
    const auto disk = loader::readConfigurationFile(file).value();
    CHECK(disk.version.exists && disk.text == before.store.baseline->text);
    const auto rejected = settled(host.extensionControls()->preview(path));
    CHECK(!rejected->hasValue() && rejected->error().code == ErrorCode::ConfigConflict);
    CHECK(!host.activeOperation() && host.session == session && a.identity().hasValue());
    const auto after = session->snapshot().value();
    CHECK(after.coordinator.desiredRevision == before.coordinator.desiredRevision);
    CHECK(after.store.persistedRevision == before.store.persistedRevision && after.store.baseline == before.store.baseline);
    CHECK(loader::readConfigurationFile(file).value().text == disk.text);
    CHECK(running(host, 1, "11111").identity().value().instance == a.identity().value().instance);
}

/** @brief 旧预览、范围篡改与等待期取消均不可影响 A 和它的消费者。 */
void verifyReview(Workbench& host, const ui::ExtensionPreview& second, const Context& a)
{
    const auto controls = host.extensionControls();
    CHECK(second.impactFingerprint.size() == 64 && !second.waitingForIdle);
    CHECK(second.affectedInstances.size() == 2);
    const auto names = second.affectedInstances.join(" ");
    CHECK(names.contains(identity) && names.contains(bridgeId) && !names.contains(editorId));
    auto stale = second;
    stale.installedHash = QString(64, QLatin1Char('f'));
    CHECK(!settled(controls->installReviewed(stale))->hasValue());
    stale = second;
    stale.impactFingerprint.clear();
    CHECK(!settled(controls->installReviewed(stale))->hasValue());
    stale = second;
    stale.affectedInstances.clear();
    CHECK(!settled(controls->installReviewed(stale))->hasValue());
    // 占用提供者的一次真实调用。忙闲只改变等待提示，不改变确认范围或打断已有调用。
    Promise<void> release;
    const auto provider = host.kernel->services().find<Provider>(providerKey).value();
    const auto call = provider.invoke([&](Provider&) { return release.task(); });
    try {
        const auto busy = wait(controls->preview(archive(2)))->value();
        CHECK(busy.waitingForIdle && busy.impactFingerprint == second.impactFingerprint);
        const auto pending = controls->installReviewed(busy);
        const auto before = host.lifecycle()->inspect(identity).value();
        CHECK(before.operation && before.update == host::UpdateState::Waiting && before.nextVersion == "2.0.0");
        CHECK(host.lifecycle()->cancel(*before.operation).hasValue());
        const auto cancelled = settled(pending);
        CHECK(!cancelled->hasValue() && cancelled->error().code == ErrorCode::OperationCancelled);
        CHECK(!host.activeOperation() && host.lifecycle()->observe(*before.operation).value().phase == host::Phase::Cancelled);
        CHECK(!call.isReady());
    } catch (...) {
        release.resolve();
        throw;
    }
    CHECK(release.resolve());
    wait(call);
    CHECK(a.identity().hasValue());
    running(host, 1, "11111");
}
} // namespace

/** @brief 第一个进程通过公开管理入口完成七类操作，第二个进程检查持久选择。 */
void exerciseLiveUpdate(Workbench& host, bool reopened)
{
    const auto controls = host.extensionControls();
    CHECK(controls && controls->preview && controls->installReviewed && controls->outputSources && host.lifecycle());
    const auto kernel = host.kernel;
    const auto session = host.session;
    const auto pid = QCoreApplication::applicationPid();
    if (reopened) {
        const auto restored = running(host, 2, "2");
        CHECK(kernel->services().find<Document>(documentKey).hasValue());
        const auto removed = host.lifecycle()->inspect(bridgeId).value();
        CHECK(removed.installation == host::Installation::Absent && !removed.configured && !removed.runtime.valid());
        CHECK(!kernel->services().find<Enhancement>(enhancementKey).hasValue());
        std::cout << "M3-06 reopened pid=" << pid << " provider=" << restored.identity().value().instance.value()
                  << " version=" << host.lifecycle()->inspect(identity).value().runningVersion.value() << '\n';
        return;
    }

    const auto doc = wait(controls->preview(archive(1, "document")))->value();
    const auto installed = complete(host, controls->installReviewed(doc), host::Action::Install);
    const auto installedRows = host.desktop()->output()->snapshot().value();
    CHECK(std::any_of(installedRows.begin(), installedRows.end(), [&](const auto& row) {
        return row.text.rfind("runtime receipt=Installation operation=" + std::to_string(installed.id.value()) + " ", 0) == 0;
    }));
    const auto original = host.lifecycle()->inspect(editorId).value().instances.at(0);
    const auto document = kernel->services().find<Document>(documentKey).value();
    const QString initial = QStringLiteral("Unsaved document");
    auto draft = initial;
    QTemporaryDir directory;
    CHECK(directory.isValid());
    QFile output(directory.filePath("export.txt"));
    Promise<void> release;
    const auto job = document.invoke([&](Document& current) {
        current.draft = draft;
        return current.exportDraft(output.fileName(), release.task(), host.scheduler);
    });
    try {
        CHECK(!output.exists());
        edit(host, document, original, job, draft);
        const auto [first, bridge] = installEnhancement(host);
        const auto oldBridge = enhanced(host, draft, 1);
        complete(host, controls->apply(ExtensionAction::Disable, identity, {}, first.sha256), host::Action::Disable);
        const auto disabled = host.lifecycle()->inspect(identity).value();
        CHECK(disabled.enablement == host::Enablement::Disabled && !disabled.runningVersion);
        CHECK(disabled.resources == host::ResourceState::Resident && disabled.installation == host::Installation::Installed);
        CHECK(!kernel->services().find<Provider>(providerKey).hasValue());
        CHECK(!kernel->services().find<Enhancement>(enhancementKey).hasValue());
        CHECK(!oldBridge.withService([](const Enhancement&) {}).hasValue());
        edit(host, document, original, job, draft);
        complete(host, controls->apply(ExtensionAction::Enable, identity, {}, first.sha256), host::Action::Enable);
        const auto a = running(host, 1, "11111");
        const auto beforeBridge = enhanced(host, draft, 1);
        const auto second = wait(controls->preview(archive(2)))->value();
        CHECK(second.installedHash == first.sha256);
        rejectIncompatiblePackage(host, a);
        verifyReview(host, second, a);
        complete(host, controls->installReviewed(second), host::Action::Update);
        const auto b = running(host, 2, "111112");
        CHECK(host.lifecycle()->inspect(identity).value().update == host::UpdateState::Applied);
        CHECK(!a.identity().hasValue() && !beforeBridge.withService([](const Enhancement&) {}).hasValue());
        const auto before = b.identity().value();
        const auto revision = session->snapshot().value().coordinator.desiredRevision;
        edit(host, document, original, job, draft);
        enhanced(host, draft, 2);

        // 降级只能在重启后生效。只读预览不改变当前代。
        const auto older = wait(controls->preview(archive(1)))->value();
        CHECK(older.installedHash == second.sha256 && older.sha256 == first.sha256);
        CHECK(older.impactFingerprint.isEmpty() && older.affectedInstances.isEmpty() && !older.waitingForIdle);
        CHECK(running(host, 2, "111112").identity().value().instance == before.instance);

        const auto third = wait(controls->preview(archive(3)))->value();
        CHECK(third.installedHash == second.sha256 && third.impactFingerprint.size() == 64);
        const auto failed = complete(host, controls->installReviewed(third), host::Action::Update, false);
        CHECK(failed.error && failed.error->code == ErrorCode::ActivationFailed);
        const auto restored = running(host, 2, "11111232");
        CHECK(host.lifecycle()->inspect(identity).value().update == host::UpdateState::Failed);
        CHECK(!b.identity().hasValue() && restored.identity().value().instance != before.instance);
        CHECK(session->snapshot().value().coordinator.desiredRevision == revision);
        // 外层安装编号连接失败的换版与回退，不能把恢复成功写成候选成功。
        const auto rows = host.desktop()->output()->snapshot().value();
        const auto related = " related=" + std::to_string(failed.id.value()) + " ";
        const auto receipt = [&](const std::string& action, InstanceId instance, const std::string& error) {
            const auto prefix = "runtime receipt=" + action + " operation=";
            const auto suffix = " instance=" + std::to_string(instance.value()) + " error=" + error;
            for (const auto& row : rows) {
                if (row.text.rfind(prefix, 0) != 0 || row.text.find(suffix) == std::string::npos) continue;
                const auto link = row.text.find(related);
                if (link != std::string::npos) return row.text.substr(prefix.size(), link - prefix.size());
            }
            return std::string{};
        };
        const auto replacement = receipt("Replacement", before.instance, "ActivationFailed");
        CHECK(failed.error->operation.valid() && replacement == std::to_string(failed.error->operation.value()));
        CHECK(!failed.error->causes.empty() && failed.error->causes.front().code == ErrorCode::ActivationFailed &&
              receipt("Recovery", restored.identity().value().instance, "none") == replacement);
        enhanced(host, draft, 2);
        complete(host, controls->apply(ExtensionAction::UninstallAndRemoveWorkspaceConfig, bridgeId, {}, bridge.sha256),
                 host::Action::Uninstall);
        CHECK(!kernel->services().find<Enhancement>(enhancementKey).hasValue());
        const auto removed = host.lifecycle()->inspect(bridgeId).value();
        CHECK(removed.installation == host::Installation::Absent && !removed.configured && !removed.runningVersion);
        CHECK(host.kernel == kernel && host.session == session && kernel->replacements().value().empty());
        CHECK(QCoreApplication::applicationPid() == pid && !output.exists());
        edit(host, document, original, job, draft);
    } catch (...) {
        release.resolve();
        throw;
    }
    CHECK(release.resolve());
    wait(job);
    CHECK(output.open(QIODevice::ReadOnly));
    const auto bytes = output.readAll();
    CHECK(bytes == initial.toUtf8() && draft != initial);
    CHECK(document.withService([&](const Document& current) { CHECK(current.draft == draft); }).hasValue());
    const auto trace = QCoreApplication::instance()->property("loom.test.live.activations").toString();
    std::cout << "M3-06 live pid=" << pid << " document=" << original.instance.value() << "/" << original.epoch
              << " activations=" << trace.toStdString() << " edits=" << draft.size() - initial.size()
              << " exportBytes=" << bytes.size() << " version=" << host.lifecycle()->inspect(identity).value().runningVersion.value()
              << '\n';
}
} // namespace plugin_runtime::workbench
