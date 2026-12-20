/** @file suite_test.cpp
 * @brief 真实会话、内核服务和磁盘配置上的组合回归。归档与原生模块由预装管理器联调覆盖。
 */
#include <plugin_runtime/host/workspace.hpp>
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include "startup_result.hpp"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <iostream>
#include <algorithm>

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::extensions;
using namespace plugin_runtime::loader;
using namespace plugin_runtime::workbench;
using host::Action;
#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)
const QString source = QStringLiteral("example.gateway");
const QString client = QStringLiteral("example.session");
const QString screen = QStringLiteral("example.ui");
const QStringList all{screen, source, client};

/** @brief 生成具有实际配套来源和版本约束的内存安装目录。 */
struct Packages final : ICatalog, InstallationOwnership {
    QMap<QString, Package> installedPackages;
    InstallLedger ledger{{}, "owner", "one"};
    QString failRemove;
    /** @brief 入口安装两项配套，服务方向为入口、会话、界面。 */
    Packages()
    {
        for (const auto& id : all) {
            Package item;
            item.moduleId = id;
            item.pluginId = id + ".plugin";
            item.name = id;
            item.kind = "service";
            item.version = "1.0.0";
            item.packageHash = item.sha256 = id + "-1";
            item.workbenchContract = "9";
            item.updateSource = UpdateSource{"example/plugin", 11};
            installedPackages.insert(id, item);
            ledger.records.insert(id, {item.packageHash, source, "batch", ledger.workspace});
        }
        for (const auto& id : {client, screen})
            installedPackages[source].companions.push_back({id, "example/plugin", 11, "1.0.0", "2.0.0", false});
    }
    /** @brief 每次获得实际回执副本。 */
    Result<InstallLedger> origins() const override { return Result<InstallLedger>::success(ledger); }
    /** @brief 模拟用户单项接管。 */
    Result<void> takeOwnership(const QString& id, const QString& hash) override
    {
        CHECK(ledger.records.value(id).packageHash == hash);
        ledger.records[id] = {hash, {}, {}, {}};
        ledger.indexHash += "-adopted";
        return Result<void>::success();
    }
    /** @brief 模拟目录内锁定及故障，不执行任何真实用户文件删除。 */
    Result<void> removeInstallation(const QString& id, const QString& hash, const std::function<Result<void>()>& guard) override
    {
        CHECK(installedPackages.value(id).packageHash == hash && guard);
        if (failRemove == id) return Result<void>::failure(makeError(ErrorCode::ConfigIo, "write failed"));
        auto ready = guard();
        if (!ready.hasValue()) return ready;
        ledger.records.remove(id);
        installedPackages.remove(id);
        ledger.indexHash += "-" + id;
        return Result<void>::success();
    }
    /** @brief 读取当前目录。 */
    Result<QVector<Package>> installed(LanguageSelection*) const override
    { return Result<QVector<Package>>::success(installedPackages.values().toVector()); }
    /** @brief 使用内置名称。 */
    Result<QJsonObject> localizations(const Package&) const override { return Result<QJsonObject>::success({}); }
    /** @brief 没有语言选择。 */
    Result<Language> selectedLanguage() const override { return Result<Language>::success({}); }
    /** @brief 验收期间不允许重新安装。 */
    Result<Package> install(const QString&, const QString&, const QString&, std::optional<QString>,
                            std::optional<UpdateSource>, std::optional<QString>) override { throw std::logic_error("install"); }
    /** @brief 不允许写入默认包。 */
    Result<void> installDefault(const QString&, const QString&) override { throw std::logic_error("seed"); }
    /** @brief 不允许创建新回执。 */
    Result<PreparedInstall> prepareLinkedInstall(const std::vector<ReviewedPackage>&) override
    { throw std::logic_error("stage"); }
    /** @brief 没有语言操作。 */
    Result<void> selectLanguage(const QString&, const QString&, bool) override { throw std::logic_error("language"); }
};

/** @brief 在临时目录中真实执行配置比较交换，可拒绝指定保存以验证回滚。 */
struct Disk final : IConfigurationWriter {
    bool refuse = false;
    /** @brief 依照同一个文件版本提交。 */
    Task<ConfigurationFileCommit> commit(std::shared_ptr<const ValidatedCandidate> value, ConfigurationFileVersion expected) override
    {
        Promise<ConfigurationFileCommit> done;
        if (refuse) done.reject(makeError(ErrorCode::ConfigIo, "test disk full"));
        else {
            const auto result = commitConfigurationFile(QString::fromStdString(expected.path), *value, expected);
            if (result.hasValue()) done.resolve(result.value());
            else done.reject(result.error());
        }
        return done.task();
    }
};

/** @brief 每个场景拥有独立会话、租约、服务图与实际配置文件。 */
struct Fixture {
    QTemporaryDir dir;
    std::shared_ptr<testing::FakeScheduler> queue = std::make_shared<testing::FakeScheduler>();
    std::shared_ptr<Kernel> kernel = std::make_shared<Kernel>(queue);
    std::shared_ptr<Packages> packages = std::make_shared<Packages>();
    std::shared_ptr<Disk> writer = std::make_shared<Disk>();
    std::shared_ptr<HostWorkspace> host;
    QString root = dir.filePath("registry");
    QString path = dir.filePath("session.yaml");
    std::shared_ptr<SuiteProgress> progress;
    QStringList started;
    bool ready = true;

    /** @brief 区分磁盘工作区、服务循环、新空工作区与尚未保存的配置。 */
    enum class Initial { Saved, Cycle, Empty, Unsaved };

    /** @brief 配置独立的三层服务，支持构造循环与缺少提供者。 */
    explicit Fixture(Initial initial = Initial::Saved)
    {
        const bool cycle = initial == Initial::Cycle;
        CHECK(dir.isValid());
        auto protection = std::make_unique<WorkspacePurgeRegistry>(root);
        checked(protection->enter());
        auto load = [this, cycle](const Package& item, ExtensionSource) {
            const auto id = item.moduleId;
            std::vector<ServiceRequirement> inputs;
            if (id != source || cycle)
                inputs.push_back(ServiceRequirement::of<int>({(id == screen ? client : id == client ? source : screen).toStdString()}));
            auto runtime = checked(kernel->registerPlugin(item.pluginId.toStdString(), [this, id](Context context) {
                started.append(id);
                checked(context.provide<int>({id.toStdString()}, std::make_shared<int>(1)));
                return completedTask();
            }, inputs, {ServiceOutput::of<int>({id.toStdString()})}));
            return Result<LoadedWorkspaceRuntime>::success({runtime, {runtime.id(), GenerationId{1},
                id.toStdString(), item.version.toStdString(), item.pluginId.toStdString()}});
        };
        WorkspacePolicy policy;
        policy.admit = [this] {
            if (!ready) return Result<void>::failure(makeError(ErrorCode::ContextClosing, "Workbench is closing."));
            return Result<void>::success();
        };
        host = std::make_shared<HostWorkspace>(queue, kernel, packages, std::move(protection), load,
            HostWorkspace::Log{}, QVector<Package>{}, Language{}, std::move(policy));
        QString yaml("formatVersion: 1\nmodules:\n");
        for (const auto& id : all) yaml += "  " + id + ": {manifest: module.json}\n";
        yaml += "plugins:\n";
        for (const auto& id : all)
            yaml += "  - {id: " + id + ", module: " + id + ", plugin: " + id + ".plugin, config: {}" +
                    (cycle ? ", disabled: true" : "") + "}\n";
        const auto target = checked(parseConfiguration(initial == Initial::Empty ? emptyWorkspaceYaml : yaml.toStdString()));
        auto disk = checked(readConfigurationFile(path));
        const bool savedWorkspace = initial == Initial::Saved || cycle;
        if (savedWorkspace) disk = checked(commitParsedConfigurationFile(path, target, disk.version)).disk;
        checked(host->open(target, {}, writer, disk));
        const auto accepted = checked(host->apply(target));
        pump();
        CHECK(accepted.settled.tryResult()->value().outcome == PlanOutcome::Applied);
        if (!savedWorkspace) return;
        const auto saved = checked(host->save(accepted.revision));
        pump();
        CHECK(saved.tryResult()->hasValue());
    }
    /** @brief 交替驱动宿主定时器和内核调度，不依赖固定任务完成延时。 */
    void pump()
    {
        QCoreApplication::processEvents();
        checked(queue->runUntilIdle());
    }
    /** @brief 驱动真实异步结算并检查预期结果。 */
    void wait(const Task<void>& task, bool success = true)
    {
        QElapsedTimer clock;
        clock.start();
        while (!task.isReady() && clock.elapsed() < 5000) {
            pump();
            QThread::msleep(1);
        }
        CHECK(task.isReady());
        if (success) checked(*task.tryResult());
        else CHECK(!task.tryResult()->hasValue());
    }
    /** @brief 仅提交通过审阅的项，不向宿主注入归属。 */
    Task<void> run(Action action, const QStringList& selected = all)
    {
        const SuiteRequest request{action, all, selected};
        const auto review = checked(host->reviewSuite(request));
        CHECK(!review.fingerprint.isEmpty());
        progress = std::make_shared<SuiteProgress>();
        return host->applySuite(request, review.fingerprint, progress);
    }
    /** @brief 释放会话与服务，配置文件寿命覆盖所有写入。 */
    ~Fixture()
    {
        host->session()->close();
        pump();
        kernel->close();
        pump();
    }
};

/** @brief 同时核验顺序及长度，不使用 Qt 5 的已弃用 MSVC 检查迭代器。 */
bool sameOrder(const QStringList& actual, const QStringList& expected)
{
    return std::equal(actual.cbegin(), actual.cend(), expected.cbegin(), expected.cend());
}

/** @brief 检查启停顺序、仅选一项、复核拒绝、撤销和安全移除。 */
void lifecycle()
{
    Fixture f;
    const QStringList down{screen, client, source};
    const QStringList up{source, client, screen};
    const auto partial = checked(f.host->reviewSuite({Action::Disable, all, {source}}));
    CHECK(partial.fingerprint.isEmpty());
    const auto stop = f.run(Action::Disable);
    f.wait(stop);
    CHECK(sameOrder(f.progress->completed, down));
    f.started.clear();
    const auto enable = f.run(Action::Enable);
    f.wait(enable);
    CHECK(sameOrder(f.progress->completed, up) && sameOrder(f.started, up));
    const auto single = f.run(Action::Disable, {screen});
    f.wait(single);
    CHECK(sameOrder(f.progress->completed, QStringList{screen}));
    const auto resume = f.run(Action::Enable, {screen});
    f.wait(resume);
    const auto remove = f.run(Action::Uninstall);
    f.wait(remove);
    CHECK(sameOrder(f.progress->completed, down) && f.packages->installedPackages.isEmpty());
    CHECK(checked(parseConfiguration(checked(readConfigurationFile(f.path)).text)).structure().entries().empty());
}

/** @brief 重复安装、手动接管、旧档案、外来工作区和额外消费者都不能被文件夹接管。 */
void retention()
{
    Fixture f;
    const SuiteRequest remove{Action::Uninstall, all, all};
    auto& records = f.packages->ledger.records;
    const auto saved = records;
    const auto review = [&] { return checked(f.host->reviewSuite(remove)); };
    records.remove(client);
    CHECK(review().fingerprint.isEmpty() && review().members.last().reason == SuiteReason::Unknown);
    records = saved;
    records[client].workspace = "another";
    CHECK(review().members.last().reason == SuiteReason::OtherWorkspace);
    records = saved;
    records[client].batch = "earlier";
    CHECK(review().members.last().reason == SuiteReason::Independent);
    records = saved;
    f.packages->installedPackages[client].version = "2.0.0";
    CHECK(review().fingerprint.isEmpty());
    f.packages->installedPackages[client].version = "1.0.0";
    CHECK(!review().fingerprint.isEmpty());
    const auto token = review().fingerprint;
    const auto task = f.host->applySuite({Action::Uninstall, {source, client}, {source, client}}, token,
                                        std::make_shared<SuiteProgress>());
    f.wait(task, false);
    CHECK(f.packages->installedPackages.size() == 3);
    // 用户通过单项启用接管配套。原套件不得卸载它或它的提供者。
    const auto disable = f.run(Action::Disable, {screen});
    f.wait(disable);
    const WorkspaceChange enable{Action::Enable, screen, records[screen].packageHash};
    const auto operation = checked(f.host->submit(enable, checked(f.host->preview(enable)).fingerprint));
    f.wait(checked(f.host->completion(operation)));
    CHECK(records[screen].batch.isEmpty());
    CHECK(review().members.first().reason == SuiteReason::Independent && review().fingerprint.isEmpty());
    CHECK(checked(f.host->reviewSuite({Action::Disable, all, {source, client}})).fingerprint.isEmpty());
    CHECK(checked(f.host->inspect(screen)).running == host::Running::Active);
}

/** @brief 两个受管工作区共用一个安装，包含禁用引用。只允许停用本工作区。 */
void shared()
{
    Fixture f;
    const auto other = f.dir.filePath("offline.yaml");
    const auto baseline = checked(readConfigurationFile(other));
    const auto profile = checked(parseConfiguration(checked(readConfigurationFile(f.path)).text));
    const auto offline = checked(setEntryEnabled(profile, client.toStdString(), false));
    const auto disk = checked(commitParsedConfigurationFile(other, offline, baseline.version));
    const SuiteRequest remove{Action::Uninstall, all, all};
    const auto token = checked(f.host->reviewSuite(remove)).fingerprint;
    {
        WorkspacePurgeRegistry second(f.root);
        checked(second.enter());
        checked(second.remember(other));
        CHECK(!second.inspect(checked(readConfigurationFile(f.dir.filePath("untracked.yaml"))).version).hasValue());
        f.wait(f.host->applySuite(remove, token, std::make_shared<SuiteProgress>()), false);
        CHECK(checked(f.host->reviewSuite(remove)).members.first().reason == SuiteReason::Shared);
    }
    const auto review = checked(f.host->reviewSuite(remove));
    CHECK(!review.fingerprint.isEmpty());
    for (const auto& step : review.members)
        CHECK(step.reason == SuiteReason::Shared && step.action == Action::Disable);
    f.wait(f.run(Action::Uninstall));
    CHECK(f.packages->installedPackages.size() == 3);
    CHECK(checked(readConfigurationFile(other)).text == disk.disk.text);
    for (const auto& id : all) CHECK(checked(f.host->inspect(id)).enablement == host::Enablement::Disabled);
}

/** @brief 外部只引用中间服务时应保留它的提供者与必需配套；没有被使用的可选项仍能单独移除。 */
void partialSharing()
{
    for (const bool optional : {false, true}) {
        Fixture f;
        f.packages->installedPackages[source].companions.back().optional = optional;
        const auto other = f.dir.filePath("partial.yaml");
        const auto config = checked(parseConfiguration(
            "formatVersion: 1\nmodules:\n  example.session: {manifest: module.json}\nplugins:\n"
            "  - {id: elsewhere, module: example.session, plugin: example.session.plugin, config: {}, disabled: true}\n"));
        const auto disk = checked(commitParsedConfigurationFile(other, config, checked(readConfigurationFile(other)).version));
        {
            WorkspacePurgeRegistry second(f.root);
            checked(second.enter());
            checked(second.remember(other));
        }
        const auto result = checked(f.host->reviewSuite({Action::Uninstall, all, all}));
        CHECK(!result.fingerprint.isEmpty() && result.members.size() == 3);
        for (const auto& row : result.members) {
            if (row.moduleId == screen && optional) {
                CHECK(row.action == Action::Uninstall && row.reason == SuiteReason::Ready);
            } else CHECK(row.action == Action::Disable && row.reason == SuiteReason::Shared);
        }
        f.wait(f.run(Action::Uninstall));
        CHECK(checked(readConfigurationFile(other)).text == disk.disk.text);
        for (const auto& id : {source, client}) {
            CHECK(f.packages->installedPackages.contains(id));
            CHECK(checked(f.host->inspect(id)).enablement == host::Enablement::Disabled);
        }
        CHECK(f.packages->installedPackages.contains(screen) == !optional);
    }
}

/** @brief 真实服务消费者不能因批量操作而失去服务。 */
void outsideConsumer()
{
    Fixture f;
    const SuiteRequest stop{Action::Disable, all, all};
    const auto token = checked(f.host->reviewSuite(stop)).fingerprint;
    auto external = checked(f.kernel->registerPlugin("outside", [](Context context) {
        checked(context.consume<int>({source.toStdString()}));
        return completedTask();
    }, {ServiceRequirement::of<int>({source.toStdString()})}));
    const auto instance = checked(f.kernel->mount(external));
    f.pump();
    CHECK(checked(instance.snapshot()).state == InstanceState::Active);
    CHECK(checked(f.host->reviewSuite(stop)).fingerprint.isEmpty());
    f.wait(f.host->applySuite(stop, token, std::make_shared<SuiteProgress>()), false);
    CHECK(checked(f.host->inspect(source)).running == host::Running::Active);
}

/** @brief 撤销时逐项保留结果，拒绝过期权限、磁盘写入失败和提交前的外部修改。 */
void interrupted()
{
    Fixture f;
    const SuiteRequest disable{Action::Disable, all, all};
    const auto preview = checked(f.host->reviewSuite(disable));
    f.packages->ledger.indexHash += "-edited";
    f.wait(f.host->applySuite(disable, preview.fingerprint, std::make_shared<SuiteProgress>()), false);
    const auto old = checked(readConfigurationFile(f.path));
    const auto closing = f.run(Action::Disable);
    f.ready = false;
    f.wait(closing, false);
    CHECK(f.progress->completed.isEmpty() && checked(readConfigurationFile(f.path)).text == old.text);
    CHECK(checked(f.host->inspect(screen)).running == host::Running::Active);
    f.ready = true;
    f.writer->refuse = true;
    f.wait(f.run(Action::Disable), false);
    CHECK(f.progress->completed.isEmpty() && checked(readConfigurationFile(f.path)).text == old.text);
    f.writer->refuse = false;
    const WorkspaceChange single{Action::Disable, screen, f.packages->ledger.records.value(screen).packageHash};
    const auto prior = checked(f.host->preview(single));
    const auto cancel = f.run(Action::Disable);
    CHECK(f.host->current() && f.host->changing());
    CHECK(!f.host->preview(single).hasValue() && !f.host->submit(single, prior.fingerprint).hasValue());
    QElapsedTimer clock;
    clock.start();
    while (f.progress->completed.isEmpty() && !cancel.isReady() && clock.elapsed() < 3000) {
        f.pump();
        QThread::msleep(1);
    }
    // 第一步已完成，下一步尚未进入生命周期，仍要保护整组操作。
    CHECK(!f.host->current() && f.host->changing());
    CHECK(!f.host->preview(single).hasValue() && !f.host->reviewSuite(disable).hasValue());
    f.progress->stop = true;
    f.wait(cancel, false);
    CHECK(!f.host->changing() && f.host->preview(single).hasValue());
    CHECK(sameOrder(f.progress->completed, QStringList{screen}));
    CHECK(checked(f.host->inspect(client)).running == host::Running::Active);
    f.wait(f.run(Action::Enable, {screen}));
    f.packages->failRemove = client;
    f.wait(f.run(Action::Uninstall), false);
    CHECK(sameOrder(f.progress->completed, QStringList{screen}) && f.progress->current == client);
    CHECK(f.packages->installedPackages.size() == 2 && !f.packages->installedPackages.contains(screen));
    CHECK(checked(f.host->inspect(client)).running == host::Running::Active);
    CHECK(checked(f.host->inspect(source)).running == host::Running::Active);
}

/** @brief 旧目录首次搭配空工作区时可以查看保留原因，不能借此更改未保存的工作区。 */
void firstOpen()
{
    const SuiteRequest remove{Action::Uninstall, all, all};
    Fixture empty(Fixture::Initial::Empty);
    empty.packages->ledger.records.clear();
    CHECK(!checked(readConfigurationFile(empty.path)).version.exists);
    const auto review = checked(empty.host->reviewSuite(remove));
    CHECK(review.fingerprint.isEmpty() && review.order.isEmpty() && review.members.size() == all.size());
    for (const auto& row : review.members) CHECK(row.reason == SuiteReason::Unknown && !row.selectable());
    empty.wait(empty.host->applySuite(remove, "invalid", std::make_shared<SuiteProgress>()), false);
    CHECK(!checked(readConfigurationFile(empty.path)).version.exists);
    CHECK(empty.packages->installedPackages.size() == all.size());
    Fixture unsaved(Fixture::Initial::Unsaved);
    CHECK(!unsaved.host->reviewSuite(remove).hasValue());
    CHECK(!checked(readConfigurationFile(unsaved.path)).version.exists);
}

/** @brief 强依赖闭环不能以任意顺序逐项启动。 */
void cycle()
{
    Fixture f(Fixture::Initial::Cycle);
    const auto review = checked(f.host->reviewSuite({Action::Enable, all, all}));
    CHECK(review.fingerprint.isEmpty() && review.order.isEmpty() && f.started.isEmpty());
}
}

/** @brief 审阅与执行失败须明确标出用例条件。 */
int main(int argc, char** argv)
{
    QCoreApplication application(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    try {
        std::cout << "suite: lifecycle\n";
        lifecycle();
        std::cout << "suite: retention\n";
        retention();
        std::cout << "suite: firstOpen\n";
        firstOpen();
        std::cout << "suite: shared\n";
        shared();
        std::cout << "suite: partialSharing\n";
        partialSharing();
        std::cout << "suite: outsideConsumer\n";
        outsideConsumer();
        std::cout << "suite: interrupted\n";
        interrupted();
        std::cout << "suite: cycle\n";
        cycle();
        return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
