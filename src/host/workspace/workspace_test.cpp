/** @file workspace_test.cpp
 * @brief 以真实内核、驱动和配置会话验证无管理器装配、管理器重挂、同代复用与错误换代拒绝。
 */
#include <plugin_runtime/host/workspace.hpp>
#include "diagnostics.hpp"
#include <algorithm>
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::extensions;
using namespace plugin_runtime::loader;
using namespace plugin_runtime::workbench;
#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

/** @brief 初次装配只读安装快照。任何自动安装、删除或语言修改均使测试失败。 */
struct ReadOnlyCatalog final : ICatalog {
    Package package;
    /** @brief 只预置一个合成业务包。 */
    ReadOnlyCatalog()
    {
        package.moduleId = "test.module";
        package.pluginId = "test.document";
        package.kind = "business";
        package.version = "1.0.0";
        package.lifecycle = "recreate";
        package.packageHash = "package-a";
        package.sha256 = "a";
        package.name = "Document";
    }
    /** @brief 返回固定目录。 */
    Result<QVector<Package>> installed(LanguageSelection*) const override
    { return Result<QVector<Package>>::success({package}); }
    /** @brief 不使用本地化文件，资源回退到包元数据。 */
    Result<QJsonObject> localizations(const Package&) const override { return Result<QJsonObject>::success({}); }
    /** @brief 没有额外语言。 */
    Result<Language> selectedLanguage() const override { return Result<Language>::success({}); }
    /** @brief 拒绝单包安装。 */
    Result<Package> install(const QString&, const QString&, const QString&, std::optional<QString>,
                            std::optional<UpdateSource>, std::optional<QString>) override { throw std::logic_error("install"); }
    /** @brief 拒绝写入预置包。 */
    Result<void> installDefault(const QString&, const QString&) override { throw std::logic_error("default"); }
    /** @brief 拒绝联装。 */
    Result<PreparedInstall> prepareLinkedInstall(const std::vector<ReviewedPackage>&) override
    { throw std::logic_error("linked install"); }
    /** @brief 拒绝移除。 */
    Result<void> removeInstallation(const QString&, const QString&, const std::function<Result<void>()>&) override
    { throw std::logic_error("remove"); }
    /** @brief 拒绝修改语言。 */
    Result<void> selectLanguage(const QString&, const QString&, bool) override { throw std::logic_error("language"); }
};

/** @brief 内存写入器只记录宿主请求，不触碰用户目录。 */
struct Writer final : IConfigurationWriter {
    ConfigurationFileSnapshot disk{{"memory/session.yaml", false, {}}, {}};
    int calls = 0;
    /** @brief 验证前一文件基线，返回可核验的写入结果。 */
    Task<ConfigurationFileCommit> commit(std::shared_ptr<const ValidatedCandidate> value,
                                         ConfigurationFileVersion expected) override
    {
        CHECK(expected.path == disk.version.path && expected.sha256 == disk.version.sha256);
        disk = {{expected.path, true, std::string(64, static_cast<char>('a' + (++calls % 5)))},
                value->source().normalizedYaml()};
        Promise<ConfigurationFileCommit> done;
        done.resolve({FileCommitOutcome::Committed, disk, {}});
        return done.task();
    }
};

/** @brief 同一业务实例穿过管理器的建立、退役与恢复。 */
void verify()
{
    auto queue = std::make_shared<testing::FakeScheduler>();
    auto pump = [&] { CHECK(queue->runUntilIdle().hasValue()); };
    auto catalog = std::make_shared<ReadOnlyCatalog>();
    auto writer = std::make_shared<Writer>();
    auto kernel = std::make_shared<Kernel>(queue);
    const auto target = parseConfiguration(
        "formatVersion: 1\nmodules: {test.module: {manifest: module.json}}\n"
        "plugins: [{id: doc, plugin: test.document, module: test.module, config: {}}]\n").value();
    int registrations = 0;
    int activations = 0;
    bool reject = false;
    const auto load = [&](const Package& p, ExtensionSource source) {
        CHECK(source == ExtensionSource::InstalledPackage);
        ++registrations;
        auto runtime = kernel->registerPlugin(p.pluginId.toStdString(), [&](Context) {
            ++activations;
            if (std::exchange(reject, false))
                return failedTask(makeError(ErrorCode::ActivationFailed, "test rejection"));
            return completedTask();
        }).value();
        return Result<LoadedWorkspaceRuntime>::success({runtime, {runtime.id(), GenerationId{1},
            p.moduleId.toStdString(), p.version.toStdString(), p.pluginId.toStdString()}});
    };
    QTemporaryDir directory;
    CHECK(directory.isValid());
    writer->disk.version.path = directory.filePath("session.yaml").toStdString();
    const auto root = directory.filePath("uninstall");
    auto protection = std::make_unique<WorkspacePurgeRegistry>(root);
    CHECK(protection->enter().hasValue());
    std::vector<host::DiagnosticRecord> rows;
    auto diagnostics = std::make_shared<host::RuntimeDiagnostics>(kernel, queue);
    diagnostics->setSink([&](const auto& row) { rows.push_back(row); });
    WorkspacePolicy policy;
    policy.diagnostics = diagnostics;
    auto host = std::make_shared<HostWorkspace>(queue, kernel, catalog, std::move(protection), load,
        HostWorkspace::Log{}, QVector<Package>{}, Language{}, std::move(policy));
    CHECK(host->open(target, {}, writer, writer->disk).hasValue());
    CHECK(host->tracksDataRemoval());
    const auto otherFile = loader::readConfigurationFile(directory.filePath("other.yaml")).value();
    const auto otherBlocked = [&] {
        WorkspacePurgeRegistry other(root);
        CHECK(other.enter().hasValue());
        CHECK(!other.plan(catalog->package, target, otherFile.version).hasValue());
    };
    otherBlocked();
    auto session = host->session();
    const auto accepted = host->apply(target).value();
    pump();
    CHECK(accepted.settled.tryResult()->value().outcome == PlanOutcome::Applied);
    CHECK(host->localization("test.module").text("metadata.name") == "Document");
    const auto before = host->snapshot().value().coordinator;
    CHECK(before.running.size() == 1 && activations == 1 && registrations == 1);
    const auto firstOperation = kernel->findInstance(before.running.front().instance).value().operation().value();
    CHECK(std::any_of(rows.begin(), rows.end(), [&](const auto& row) {
        return row.text.rfind("runtime receipt=Configuration ", 0) == 0 && row.operation == firstOperation.id &&
               row.text.find(" revision=" + std::to_string(accepted.revision) + " instance=" +
                             std::to_string(firstOperation.instance.value()) + " ") != std::string::npos;
    }));
    {
        const auto cleanup = host->planDataRemoval(catalog->package).value();
        CHECK(cleanup->currentAlias == "test.module" && cleanup->configurations.contains("{}"));
        WorkspacePurgeRegistry late(root);
        CHECK(!late.enter().hasValue());
    }
    const auto lookup = host->originLookup();
    const auto document = kernel->findInstance(before.running.front().instance).value().whenActiveAfter().tryResult()->value();
    const auto origin = lookup(document);
    CHECK(origin && origin->moduleId == "test.module" && origin->pluginId == "test.document");
    CHECK(origin->runtime == document.source().value().runtime && origin->generation == GenerationId{1});
    int bindings = 0;
    std::weak_ptr<WorkspaceAccess> access = host;
    auto manager = kernel->registerPlugin("test.manager", [&](Context) {
        const auto workspace = access.lock();
        CHECK(workspace && workspace->residents().size() == 1);
        const auto state = workspace->inspect("test.module").value();
        CHECK(state.running == host::Running::Active && state.generation == GenerationId{1});
        CHECK(state.instances.size() == 1 && state.configured == 1);
        ++bindings;
        return completedTask();
    }).value();
    auto first = kernel->mount(manager).value();
    pump();
    CHECK(bindings == 1 && !lookup(first.whenActiveAfter().tryResult()->value()));
    auto stopped = first.stop();
    pump();
    CHECK(stopped.tryResult()->value().quiescent);
    // 在没有管理器的整个间隙，其他进程仍不能改写此工作区。
    otherBlocked();
    CHECK(lookup(document).has_value());
    auto second = kernel->remount(first).value();
    pump();
    CHECK(second.snapshot().value().state == InstanceState::Active && bindings == 2);
    const auto after = host->snapshot().value().coordinator;
    CHECK(after.desiredRevision == before.desiredRevision && host->session() == session);
    CHECK(after.running.size() == 1 && after.running.front().instance == before.running.front().instance);
    CHECK(after.running.front().epoch == before.running.front().epoch && activations == 1 && registrations == 1);
    CHECK(!host->open(target, {}, writer, writer->disk).hasValue());
    auto other = catalog->package;
    other.sha256 = "b";
    CHECK(!host->attach(other, "test.module").hasValue());
    CHECK(!host->attach(catalog->package, "other.module").hasValue());
    const auto current = host->resident("test.module").value();
    CHECK(!host->publishReplacement(current.definition.runtime.id(), other, current.definition, current.outputSource).hasValue());
    CHECK(host->resident("test.module")->package.sha256 == "a" && registrations == 1);
    auto saved = host->save(after.desiredRevision).value();
    pump();
    CHECK(saved.tryResult()->value().outcome == SaveOutcome::Written && writer->calls == 1);
    const auto change = [&](host::Action action, bool success = true) {
        const WorkspaceChange request{action, catalog->package.moduleId, catalog->package.packageHash};
        const auto preview = host->preview(request).value();
        CHECK(preview.fingerprint.size() == 64);
        const auto id = host->submit(request, preview.fingerprint).value();
        CHECK(host->current() == id && host->inspect(request.moduleId).value().operation == id);
        CHECK(!host->submit(request, preview.fingerprint).hasValue());
        auto receipt = host->completion(id).value();
        QElapsedTimer clock;
        clock.start();
        while (!receipt.isReady()) {
            CHECK(clock.elapsed() < 3000);
            QCoreApplication::processEvents();
            pump();
            QThread::msleep(1);
        }
        if (!receipt.tryResult()->hasValue() && success) throw std::runtime_error(receipt.tryResult()->error().message);
        CHECK(receipt.tryResult()->hasValue() == success && !host->current());
        const auto final = host->observe(id).value();
        CHECK(final.request.action == action && final.phase == (success ? host::Phase::Applied : host::Phase::Failed));
        pump();
        CHECK(std::any_of(rows.begin(), rows.end(), [&](const auto& row) {
            return row.operation == id && row.text.rfind("runtime receipt=Configuration ", 0) == 0 &&
                   row.error.has_value() != success;
        }));
        for (const auto& row : rows) {
            CHECK(row.text.find("test rejection") == std::string::npos);
            CHECK(row.text.find(writer->disk.version.path) == std::string::npos);
        }
        CHECK(!host->cancel(id).hasValue());
        CHECK(!host->submit(request, preview.fingerprint).hasValue());
        return host->inspect(request.moduleId).value();
    };
    const auto original = host->inspect("test.module").value();
    CHECK(original.runningVersion == "1.0.0" && original.enablement == host::Enablement::Enabled);
    const WorkspaceChange retry{host::Action::Recover, catalog->package.moduleId, catalog->package.packageHash};
    CHECK(original.canRecreate && !original.canRecover && !host->preview(retry).hasValue());
    const auto rebuilt = change(host::Action::Recreate);
    CHECK(!lookup(document));
    CHECK(rebuilt.instances.size() == 1 && rebuilt.instances.front().instance != original.instances.front().instance);
    CHECK(rebuilt.generation == original.generation && registrations == 1 && activations == 2);
    reject = true;
    const auto failed = change(host::Action::Recreate, false);
    CHECK(failed.running == host::Running::Failed && !failed.runningVersion && !failed.diagnostics.empty());
    CHECK(failed.canRecover && !failed.canRecreate);
    const auto recovered = change(host::Action::Recover);
    CHECK(recovered.running == host::Running::Active && recovered.runningVersion == original.runningVersion);
    const auto disabled = change(host::Action::Disable);
    CHECK(disabled.enablement == host::Enablement::Disabled && !disabled.runningVersion);
    CHECK(disabled.resources == host::ResourceState::Resident && disabled.installation == host::Installation::Installed);
    CHECK(!disabled.canRecover && !disabled.canRecreate);
    const auto installed = catalog->package;
    catalog->package.version = "2.0.0";
    catalog->package.sha256 = "b";
    catalog->package.packageHash = "package-b";
    const auto staged = host->inspect("test.module").value();
    CHECK(staged.update == host::UpdateState::RestartRequired && staged.installedVersion == "2.0.0");
    CHECK(staged.nextVersion == staged.installedVersion && !staged.runningVersion && !staged.canRecreate);
    catalog->package = installed;
    const auto enabled = change(host::Action::Enable);
    CHECK(enabled.running == host::Running::Active && enabled.generation == original.generation && registrations == 1);
    // 同一插件可同时作为父项和子项。快照覆盖完整树，重建每个实例只激活一次。
    const auto nested = parseConfiguration(
        "formatVersion: 1\nmodules: {test.module: {manifest: module.json}}\n"
        "plugins: [{id: doc, plugin: test.document, module: test.module, config: {}, "
        "children: [{id: page, plugin: test.document, module: test.module, config: {}}]}]\n").value();
    const auto mounted = host->apply(nested).value();
    pump();
    CHECK(mounted.settled.tryResult()->value().outcome == PlanOutcome::Applied);
    const auto count = activations;
    const auto tree = change(host::Action::Recreate);
    CHECK(tree.configured == 2 && tree.instances.size() == 2 && activations == count + 2);
    CHECK(tree.instances.back().parent == tree.instances.front().instance);
    CHECK(tree.instances.front().instance != enabled.instances.front().instance);
    const auto missing = host->inspect("test.unknown").value();
    CHECK(missing.installation == host::Installation::Absent && missing.resources == host::ResourceState::Released);
    CHECK(missing.enablement == host::Enablement::Unconfigured && missing.running == host::Running::Stopped);

    auto closed = session->close();
    pump();
    CHECK(closed.tryResult()->hasValue());
    auto exit = kernel->close();
    pump();
    CHECK(exit.tryResult()->value().quiescent);
    auto stoppedDiagnostics = diagnostics->close();
    pump();
    CHECK(stoppedDiagnostics.tryResult()->value().quiescent);
    host.reset();
    CHECK(access.expired() && !lookup(document));
    WorkspacePurgeRegistry successor(root);
    CHECK(successor.enter().hasValue());
    CHECK(successor.plan(catalog->package, target, otherFile.version).hasValue());
}
}

/** @brief 失败输出被破坏的断言，供 CTest 捕获。 */
int main(int argc, char** argv)
{
    QCoreApplication application(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    try { verify(); return 0; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
