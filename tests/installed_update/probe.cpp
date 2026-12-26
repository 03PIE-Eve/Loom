/** @file probe.cpp
 * @brief 从真实工作台控制面验收 Windows DLL、服务与工作区的同进程换代和失败回退。
 */
#include "brand.hpp"
#include "workbench.hpp"
#include "workspace_extension_contract.hpp"
#include "check.hpp"
#include "scenario.hpp"
#include <plugin_runtime/loader/qt_file.hpp>
#include <plugin_runtime/module/manager.hpp>
#include <plugin_runtime/ui/extensions.hpp>
#include <plugin_runtime_abi/state.h>
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace pilot {
using namespace plugin_runtime::workbench;
namespace {
/** @brief 与安装目录分开记录当前代和实例，允许首次升级时两者不同。 */
struct Active {
    GenerationId generation;
    InstanceId instance;
    QString dll;
    ServiceRef<Primary> reader;
};

/** @brief 对照操作系统的已映射文件，禁止只看安装目录或同名 DLL。 */
void verifyImage(const QString& path, const QString& digest)
{
#ifdef Q_OS_WIN
    const auto native = QDir::toNativeSeparators(path).toStdWString();
    const auto image = GetModuleHandleW(native.c_str());
    CHECK(image);
    std::wstring buffer(32768, L'\0');
    const auto length = GetModuleFileNameW(image, buffer.data(), static_cast<DWORD>(buffer.size()));
    CHECK(length && length < buffer.size());
    buffer.resize(length);
    CHECK(QFileInfo(QString::fromStdWString(buffer)) == QFileInfo(path));
#endif
    QFile file(path);
    CHECK(file.open(QIODevice::ReadOnly));
    CHECK(QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex() == digest.toLatin1());
}

/** @brief 要求安装器、宿主驻留表、内核和 Windows 实际映射指向同一目标。 */
Active inspect(Workbench& bench, const extensions::Package& installed, const extensions::Package& running)
{
    const auto controls = bench.extensionControls();
    const bool pending = running.packageHash != installed.packageHash;
    const auto list = controls->list().value();
    const auto row = std::find_if(list.begin(), list.end(), [](const auto& entry) { return entry.id == moduleId; });
    CHECK(row != list.end() && row->packageHash == installed.packageHash && row->version == installed.version);
    CHECK(row->instances == 1 && !row->missing && row->pending == pending);
    CHECK(row->enablement == ui::ExtensionEnablement::Enabled);
    const auto state = bench.lifecycle()->inspect(moduleId).value();
    CHECK(state.running == host::Running::Active && state.runningVersion == running.version.toStdString());
    CHECK(state.installedHash == installed.packageHash.toStdString() && state.instances.size() == 1);
    CHECK(pending ? state.update == host::UpdateState::RestartRequired : !state.nextVersion);
    const auto sources = controls->outputSources().value();
    CHECK(std::count_if(sources.begin(), sources.end(), [&](const auto& source) {
        return source.moduleId == moduleId && source.pluginId == pluginId &&
               source.moduleVersion == running.version.toStdString() && source.generation == state.generation &&
               source.runtime == state.runtime;
    }) == 1);
    QString path;
    const auto images = module::ModuleManager{}.snapshot().value();
    for (const auto& image : images) {
        if (image.manifest.moduleId != moduleId || image.role != module::GenerationRole::Current) continue;
        CHECK(path.isEmpty() && image.generation == state.generation);
        CHECK(image.manifest.moduleVersion == running.version.toStdString() && image.manifest.sha256 == running.sha256.toStdString());
        path = QString::fromStdString(image.libraryPath);
    }
    CHECK(!path.isEmpty());
    verifyImage(path, running.sha256);
    const auto instance = state.instances.front().instance;
    const auto reader = bench.kernel->services().find<Primary>(primaryKey).value();
    std::cout << "UPDATE pid=" << QCoreApplication::applicationPid() << " installed=" << installed.version.toStdString()
              << " running=" << running.version.toStdString() << " pending=" << pending
              << " generation=" << state.generation.value() << " instance=" << instance.value()
              << " dll=" << running.sha256.toStdString() << " module=" << moduleId << std::endl;
    return {state.generation, instance, path, reader};
}

/** @brief 整个操作期间父实例保留。每次切换均须先断开，再从下一代端口建立一次连接。 */
struct Subscriber {
    std::optional<ServiceRef<Primary>> current;
    unsigned int connected = 0;
    unsigned int disconnected = 0;
};

/** @brief 以实际的受管订阅检查切换和回退，无独立的测试用重绑逻辑。 */
std::shared_ptr<Subscriber> subscribe(Kernel& kernel)
{
    auto client = std::make_shared<Subscriber>();
    mount(kernel, "test.update.subscriber", [client](Context owner) {
        const auto child = observeService<Primary>(owner, primaryKey, [client](std::optional<ServiceRef<Primary>> ref) {
            CHECK(bool(ref) != bool(client->current));
            client->current = std::move(ref);
            if (client->current) ++client->connected;
            else ++client->disconnected;
        });
        return child.hasValue() ? completedTask() : failedTask(child.error());
    });
    return client;
}

using Connections = std::map<std::pair<std::string, InstanceId>, InstanceSnapshot>;

/** @brief 核对所有目标端口、转发服务和真实订阅。保留连接的父节点和实例，只推进激活代次。 */
Connections inspectBindings(Kernel& kernel, const Active& active, const std::vector<Expected>& expected,
                            const Subscriber& client, unsigned int round, const Connections& prior = {})
{
    until([&] {
        if (!client.current || client.connected < round) return false;
        const auto graph = kernel.services().dependencyGraph().value();
        // 租约在激活回调返回前已可见。等待所有消费者提交，再核对实例、父节点与代次。
        const auto tree = kernel.snapshot(KernelView::Tree).value();
        const auto activeConsumer = [&](const auto& consumer) {
            return std::any_of(tree.instances.begin(), tree.instances.end(), [&](const auto& entry) {
                return entry.instance == consumer.instance && entry.state == InstanceState::Active &&
                       entry.epoch == consumer.epoch;
            });
        };
        return std::all_of(expected.begin(), expected.end(), [&](const auto& port) {
            return std::any_of(graph.bindings.begin(), graph.bindings.end(), [&](const auto& row) {
                return row.binding.key.name == port.key.name && row.binding.state == BindingState::Published &&
                       row.consumers.size() >= port.minimum &&
                       std::all_of(row.consumers.begin(), row.consumers.end(), activeConsumer);
            });
        });
    }, "missing published port or managed connection");
    CHECK(client.connected == round && client.disconnected + 1 == round);
    CHECK(client.current->withService([](Primary&) {}).hasValue());
    const auto graph = kernel.services().dependencyGraph().value();
    const auto tree = kernel.snapshot(KernelView::Tree).value();
    Connections connections;
    for (const auto& port : expected) {
        const auto binding = std::find_if(graph.bindings.begin(), graph.bindings.end(), [&](const auto& row) {
            return row.binding.key.name == port.key.name && row.binding.state == BindingState::Published;
        });
        CHECK(binding != graph.bindings.end() && binding->managedProvider);
        CHECK(port.relay ? binding->provider != active.instance : binding->provider == active.instance);
        CHECK(binding->consumers.size() >= port.minimum);
        for (const auto& consumer : binding->consumers) {
            const auto row = std::find_if(tree.instances.begin(), tree.instances.end(), [&](const auto& entry) {
                return entry.instance == consumer.instance;
            });
            CHECK(consumer.managed && row != tree.instances.end() && row->state == InstanceState::Active);
            CHECK(row->epoch == consumer.epoch && !consumer.activeCalls && row->parent.valid());
            const auto key = std::make_pair(port.key.name, row->instance);
            CHECK(connections.emplace(key, *row).second);
            if (!prior.empty()) {
                const auto& old = prior.at(key);
                CHECK(old.parent == row->parent && old.epoch < row->epoch);
            }
            std::cout << "UPDATE service=" << port.key.name << " connection=" << row->instance.value()
                      << " parent=" << row->parent.value() << " epoch=" << row->epoch
                      << " provider=" << binding->provider.value() << std::endl;
        }
    }
    CHECK(!connections.empty() && (prior.empty() || connections.size() == prior.size()));
    return connections;
}

/** @brief 以用户实际可见的管理器审阅样本，保留当次影响范围。 */
ui::ExtensionPreview review(Workbench& bench, const QString& path)
{
    const auto preview = completed(bench.extensionControls()->preview(path))->value();
    CHECK(!preview.sha256.isEmpty() && preview.companions.empty());
    std::cout << "UPDATE preview=" << QFileInfo(path).baseName().toStdString() << " package=" << preview.sha256.toStdString()
              << " pending=" << preview.item.pending << " waiting=" << preview.waitingForIdle
              << " affected=" << preview.affectedInstances.size() << std::endl;
    return preview;
}

/** @brief 审阅不得改变作用域。占用真实租约期间禁止切换，取消必须保持旧服务。 */
void cancelWhileBusy(Workbench& bench, const Active& previous, const QString& path, const ui::ExtensionPreview& idle)
{
    const auto controls = bench.extensionControls();
    CHECK(previous.reader.withService([](Primary&) {}).hasValue());
    auto changed = idle;
    changed.impactFingerprint.clear();
    CHECK(!settled(controls->installReviewed(changed))->hasValue());
    changed = idle;
    changed.affectedInstances.clear();
    CHECK(!settled(controls->installReviewed(changed))->hasValue());
    Promise<void> release;
    const auto call = previous.reader.invoke([&](Primary&) { return release.task(); });
    try {
        const auto busy = review(bench, path);
        CHECK(busy.waitingForIdle && busy.impactFingerprint == idle.impactFingerprint);
        const auto pending = controls->installReviewed(busy);
        const auto state = bench.lifecycle()->inspect(moduleId).value();
        CHECK(state.operation && state.update == host::UpdateState::Waiting && state.nextVersion == nextVersion);
        CHECK(bench.lifecycle()->cancel(*state.operation).hasValue());
        const auto cancelled = settled(pending);
        CHECK(!cancelled->hasValue() && cancelled->error().code == ErrorCode::OperationCancelled);
        CHECK(!bench.activeOperation() && !call.isReady());
        CHECK(bench.lifecycle()->observe(*state.operation).value().phase == host::Phase::Cancelled);
    } catch (...) {
        release.resolve();
        throw;
    }
    CHECK(release.resolve());
    completed(call);
    CHECK(previous.reader.withService([](Primary&) {}).hasValue());
    std::cout << "UPDATE reviewTamperingRejected=2 waitingCancelled=1 originalService=ok" << std::endl;
}

/** @brief 区分正常提交、状态导入失败和业务激活失败。 */
enum class Outcome { Applied, RestoreRejected, ActivationRejected };

/** @brief 候选失败时同时检查宿主终态与底层错误，避免把预检拒绝误当成已执行回退。 */
host::OperationSnapshot replace(Workbench& bench, const ui::ExtensionPreview& preview, const Active& current, Outcome expected)
{
    const bool success = expected == Outcome::Applied;
    Promise<void> release;
    std::optional<Task<void>> held;
    if (success) held = current.reader.invoke([&](Primary&) { return release.task(); });
    const auto task = bench.extensionControls()->installReviewed(preview);
    const auto operation = bench.activeOperation();
    if (held) {
        // 在审阅后才出现的调用也必须阻塞换版。跨越多个宿主轮询周期后释放租约。
        QEventLoop loop;
        QTimer::singleShot(60, &loop, &QEventLoop::quit);
        loop.exec();
        const auto waiting = bench.lifecycle()->inspect(moduleId);
        const bool blocked = !task.isReady() && !held->isReady();
        CHECK(release.resolve());
        completed(*held);
        CHECK(blocked && waiting.hasValue() && waiting.value().update == host::UpdateState::Waiting);
        CHECK(waiting.value().generation == current.generation);
        std::cout << "UPDATE waitingAfterReview=1 released=1" << std::endl;
    }
    if (!operation) completed(task);
    CHECK(operation && operation->request.action == host::Action::Update);
    const auto receipt = bench.lifecycle()->completion(operation->id).value();
    const auto result = settled(task);
    if (!result->hasValue()) {
        std::cout << "UPDATE rejected operation=" << operation->id.value() << " " << result->error().phase
                  << " " << result->error().message << std::endl;
        for (const auto& cause : result->error().causes) std::cout << "UPDATE cause=" << cause.message << std::endl;
    }
    CHECK(result->hasValue() == success && !bench.activeOperation());
    CHECK(receipt.isReady() && receipt.tryResult()->hasValue() == success);
    const auto final = bench.lifecycle()->observe(operation->id).value();
    CHECK(final.phase == (success ? host::Phase::Applied : host::Phase::Failed));
    if (!success) {
        CHECK(final.error && final.error->code == ErrorCode::ActivationFailed && final.error->operation.valid());
        CHECK(!final.error->causes.empty());
        const auto& cause = final.error->causes.front();
        if (expected == Outcome::RestoreRejected) {
            CHECK(cause.code == ErrorCode::ConfigInvalid);
            CHECK(cause.message == "state operation rejected, status " + std::to_string(PLUGIN_RUNTIME_E_FAILED));
        } else {
            CHECK(cause.code == ErrorCode::ActivationFailed && cause.message == "fixture activation rejected");
        }
    }
    return final;
}

/** @brief 换版和恢复记录必须属于同一操作，并各自对应退役和恢复的真实实例。 */
void recovery(Workbench& bench, const host::OperationSnapshot& failed, const Active& previous, const Active& restored,
              Outcome expected)
{
    const auto rows = bench.desktop()->output()->snapshot().value();
    const auto receipt = [&](const std::string& action, InstanceId instance, const std::string& error) {
        const auto prefix = "runtime receipt=" + action + " operation=" + std::to_string(failed.error->operation.value()) +
            " related=" + std::to_string(failed.id.value()) + " ";
        const auto suffix = " instance=" + std::to_string(instance.value()) + " error=" + error;
        return std::any_of(rows.begin(), rows.end(), [&](const auto& row) {
            return row.text.rfind(prefix, 0) == 0 && row.text.find(suffix) != std::string::npos;
        });
    };
    // 诊断流对 ConfigInvalid 只写枚举数值，宿主终态仍统一为 ActivationFailed。
    const auto cause = expected == Outcome::RestoreRejected
        ? std::to_string(static_cast<int>(ErrorCode::ConfigInvalid)) : "ActivationFailed";
    CHECK(receipt("Replacement", previous.instance, cause));
    CHECK(receipt("Recovery", restored.instance, "none"));
    CHECK(restored.instance != previous.instance && restored.generation == previous.generation && restored.dll == previous.dll);
    std::cout << (expected == Outcome::RestoreRejected ? "UPDATE restoreFailed" : "UPDATE activationFailed")
              << "=1 recovered=1 related=" << failed.id.value()
              << " replacement=" << failed.error->operation.value() << std::endl;
}
} // namespace

/** @brief 所有步骤通过同一管理入口，只有迁移与持久化检查跨进程。 */
void exercise(Workbench& bench, const QDir& samples, const QString& step, const QString& mode, const QStringList& companions)
{
    const bool integrated = mode == "integrated";
    const auto work = samples.filePath(QCoreApplication::applicationName());
    CHECK(QDir().mkpath(work));
    completed(bench.open(std::nullopt, work));
    CHECK(bench.desktop() && !bench.workspaceOpeningError());
    bench.showDesktop([] {}).value();
    bench.confirmDesktopStartup().value();
    Scenario sample;
    if (integrated) sample.prepare(*bench.kernel, true);
    completed(bench.applyInitial().settled);
    bench.confirmBundledStartup().value();
    if (!integrated) {
        if (step != "migrate") {
            const auto before = bench.lifecycle()->inspect(moduleId).value();
            std::cout << "UPDATE pendingBeforeSetup=" << (before.running == host::Running::Pending) << std::endl;
        }
        sample.prepare(*bench.kernel, false);
    }
    const auto controls = bench.extensionControls();
    CHECK(controls && controls->outputSources && controls->preview && controls->installReviewed && bench.lifecycle());
    const auto archive = [&](const QString& name) { return samples.filePath(name + ".pluginpkg"); };
    const auto package = [&](const QString& name, const QString& version) {
        const auto entry = extensions::Catalog::preview(archive(name)).value();
        CHECK(entry.moduleId == moduleId && entry.pluginId == pluginId && entry.version == version);
        CHECK(entry.workbenchContract == "9" && entry.stateTransfer == (name != "old" && transfersState));
        CHECK(entry.lifecycle == (name == "old" ? oldPolicy : "replaceWhenIdle"));
        return entry;
    };
    const auto a = package("first", firstVersion);
    if (step == "migrate") {
        const auto old = package("old", oldVersion);
        completed(controls->installReviewed(review(bench, archive("old"))));
        const auto before = inspect(bench, old, old);
        const auto update = review(bench, archive("first"));
        CHECK(update.installedHash == old.packageHash && update.impactFingerprint.isEmpty());
        completed(controls->installReviewed(update));
        const auto after = inspect(bench, a, old);
        CHECK(before.instance == after.instance && before.generation == after.generation);
        CHECK(before.reader.withService([](Primary&) {}).hasValue());
        return;
    }

    const auto b = package("next", nextVersion);
    CHECK(a.packageHash != b.packageHash && a.sha256 != b.sha256);
    const auto kernel = bench.kernel;
    const auto session = bench.session;
    const auto pid = QCoreApplication::applicationPid();
    std::map<QString, std::pair<GenerationId, InstanceId>> peers;
    for (const auto& name : companions) {
        CHECK(QRegularExpression("^[a-z]+$").match(name).hasMatch());
        const auto file = archive(name);
        if (step == "live") completed(controls->installReviewed(review(bench, file)));
        const auto entry = extensions::Catalog::preview(file).value();
        const auto id = entry.moduleId;
        const auto state = bench.lifecycle()->inspect(id).value();
        CHECK(state.installedHash == entry.packageHash.toStdString() && state.running == host::Running::Active);
        CHECK(state.instances.size() == 1);
        CHECK(peers.emplace(id, std::make_pair(state.generation, state.instances.front().instance)).second);
    }
    std::map<InstanceId, InstanceId> standby;
    const auto checkPeers = [&] {
        for (const auto& peer : peers) {
            const auto state = bench.lifecycle()->inspect(peer.first).value();
            CHECK(state.running == host::Running::Active && state.instances.size() == 1);
            CHECK(std::make_pair(state.generation, state.instances.front().instance) == peer.second);
        }
        if (mode != "waiting") return;
        const auto graph = kernel->services().dependencyGraph().value();
        const auto tree = kernel->snapshot(KernelView::Tree).value();
        std::map<InstanceId, InstanceId> pending;
        for (const auto& row : graph.instances) {
            if (row.outputs.empty() || std::none_of(row.dependencies.begin(), row.dependencies.end(),
                [&](const auto& key) { return key.name == primaryKey.name; })) continue;
            const auto found = std::find_if(tree.instances.begin(), tree.instances.end(), [&](const auto& instance) {
                return instance.instance == row.instance && instance.state == InstanceState::Pending;
            });
            CHECK(found != tree.instances.end() && row.parent.valid());
            pending.emplace(row.instance, row.parent);
        }
        CHECK(!pending.empty() && (standby.empty() || standby == pending));
        standby = std::move(pending);
        std::cout << "UPDATE pendingConnections=" << standby.size() << std::endl;
    };
    const auto client = subscribe(*kernel);
    sample.attach(*kernel, integrated);
    const auto expected = sample.ports(integrated);
    if (step == "reopen") {
        const auto reopened = inspect(bench, b, b);
        inspectBindings(*kernel, reopened, expected, *client, 1);
        sample.verify(*kernel, "reopen", integrated);
        checkPeers();
        return;
    }
    CHECK(step == "live");
    const auto previous = inspect(bench, a, a);
    const auto oldBinding = inspectBindings(*kernel, previous, expected, *client, 1);
    sample.verify(*kernel, "first", integrated);
    checkPeers();
    const auto next = review(bench, archive("next"));
    CHECK(!next.item.pending && !next.waitingForIdle && next.installedHash == a.packageHash);
    CHECK(next.impactFingerprint.size() == 64 && next.affectedInstances.size() >= 2);
    cancelWhileBusy(bench, previous, archive("next"), next);
    const auto firstRetired = sample.retirement(*kernel, integrated);
    replace(bench, review(bench, archive("next")), previous, Outcome::Applied);
    firstRetired();
    auto current = inspect(bench, b, b);
    CHECK(bench.lifecycle()->inspect(moduleId).value().update == host::UpdateState::Applied);
    CHECK(current.generation != previous.generation && current.instance != previous.instance && current.dll != previous.dll);
    CHECK(!previous.reader.withService([](Primary&) {}).hasValue());
    CHECK(pid == QCoreApplication::applicationPid() && kernel == bench.kernel && session == bench.session);
    CHECK(!settled(controls->installReviewed(next))->hasValue());
    auto bindings = inspectBindings(*kernel, current, expected, *client, 2, oldBinding);
    sample.verify(*kernel, "next", integrated);
    checkPeers();
    const auto downgrade = review(bench, archive("first"));
    CHECK(downgrade.impactFingerprint.isEmpty() && !downgrade.waitingForIdle && downgrade.installedHash == b.packageHash);
    static_assert(transfersState == (failures.restore != nullptr));
    const auto revision = session->snapshot().value().coordinator.desiredRevision;
    unsigned round = 2;
    const auto reject = [&](const QString& name, const QString& version, Outcome outcome) {
        const auto broken = package(name, version);
        const auto failure = review(bench, archive(name));
        CHECK(failure.installedHash == b.packageHash && failure.sha256 == broken.packageHash &&
              failure.impactFingerprint.size() == 64);
        const auto retired = sample.retirement(*kernel, integrated);
        const auto failed = replace(bench, failure, current, outcome);
        retired();
        const auto restored = inspect(bench, b, b);
        CHECK(bench.lifecycle()->inspect(moduleId).value().update == host::UpdateState::Failed);
        CHECK(!current.reader.withService([](Primary&) {}).hasValue());
        CHECK(pid == QCoreApplication::applicationPid() && kernel == bench.kernel && session == bench.session);
        CHECK(session->snapshot().value().coordinator.desiredRevision == revision);
        recovery(bench, failed, current, restored, outcome);
        bindings = inspectBindings(*kernel, restored, expected, *client, ++round, bindings);
        sample.verify(*kernel, outcome == Outcome::RestoreRejected ? "afterImportFailure" : "restored", integrated);
        checkPeers();
        current = restored;
    };
    if constexpr (transfersState) reject("restore", failures.restore, Outcome::RestoreRejected);
    reject("failed", failures.activation, Outcome::ActivationRejected);
}
} // namespace pilot

/** @brief 仅允许一轮测试使用随机档案。正常退出必须等待全部服务静止。 */
int main(int argc, char** argv)
{
    using namespace pilot;
    try {
        QApplication app(argc, argv);
        app.setQuitOnLastWindowClosed(false);
        app.setOrganizationName("LoomTest");
        QStandardPaths::setTestModeEnabled(true);
        const auto args = app.arguments();
        CHECK(args.size() >= 5 && (args[4] == "direct" || args[4] == "integrated" || args[4] == "waiting"));
        CHECK((args.size() == 5) == (args[4] == "direct"));
        CHECK(QRegularExpression("^Swap-[a-f0-9]{32}$").match(args[2]).hasMatch());
        app.setApplicationName(args[2]);
        app.setApplicationVersion(PLUGIN_RUNTIME_PRODUCT_VERSION);
        const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
        CHECK(data.dirName() == args[2] && (args[3] != "migrate" || !data.exists()));
        applyBrand(app, QDir(app.applicationDirPath() + "/system/branding"), QDir(data.filePath("branding")));
        Workbench bench;
        exercise(bench, QDir(args[1]), args[3], args[4], args.mid(5));
        completed(bench.close());
        bench.scheduler->close().value();
        CHECK(bench.closePhase() == ClosePhase::Closed);
        std::cout << "UPDATE PASS " << args[4].toStdString() << " " << args[3].toStdString() << std::endl;
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << "UPDATE FAIL " << error.what() << std::endl;
        return EXIT_FAILURE;
    }
}
