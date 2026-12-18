/** @file journal_test.cpp
 * @brief 安装事务跨进程中断后按原始字节恢复，再从磁盘重建运行实例并核对回执。
 */
#include "journal.hpp"
#include "restart_process.hpp"
#include <plugin_runtime/loader/kernel_driver.hpp>
#include <plugin_runtime/loader/qt_file.hpp>
#include <plugin_runtime/testing/fake_scheduler.hpp>
#ifdef PLUGIN_RUNTIME_TEST_HOST_CATALOG
#include <plugin_runtime/extensions/catalog.hpp>
#endif
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>
#include <cstdlib>

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::loader;
using namespace plugin_runtime::extensions::detail;
using restart_test::check;

/** @brief 固定两代业务包的发布指纹和目录字节；新索引保留旧发布记录，当前选择只有一个。 */
QByteArray indexFixture(bool updated)
{
    QJsonObject releases{{"test.module/1.0.0", "fdde2979daaad125ab7aa0ec5bf89d3690d71d0efbd8408cce103a7765cb7c79"}};
    if (updated)
        releases.insert("test.module/2.0.0", "e3b408d09b1e1b1f775fb5024c954dd987af2f411c8bd7137edab3c415f3050b");
    const QJsonObject package{{"formatVersion", 2}, {"kind", "business"}, {"name", "Journal fixture"},
        {"publisher", "Loom"}, {"moduleId", "test.module"}, {"pluginId", "test.document"},
        {"version", updated ? "2.0.0" : "1.0.0"}, {"sha256", QString(64, QLatin1Char(updated ? '2' : '1'))},
        {"packageHash", QString(64, QLatin1Char(updated ? 'b' : 'a'))}};
    return QJsonDocument(QJsonObject{{"formatVersion", 1}, {"extensions", QJsonArray{package}},
                                     {"releases", releases}}).toJson(QJsonDocument::Compact);
}
const QByteArray oldIndex = indexFixture(false);
const QByteArray newIndex = indexFixture(true);
const QByteArray oldWorkspace =
    "# keep my settings\r\nformatVersion: 1\nmodules: {test.module: {manifest: module.json}}\n"
    "plugins: [{id: doc, plugin: test.document, module: test.module, config: {edition: 1}}]\n";

/** @brief 返回真实配置写入器将要保存的规范文本。 */
QByteArray normalized(const QByteArray& text)
{
    return QByteArray::fromStdString(parseConfiguration(text.toStdString()).value().normalizedYaml());
}
const QByteArray newWorkspace = normalized(QByteArray(oldWorkspace).replace("edition: 1", "edition: 2"));

/** @brief 原子写入模拟外部配置写者和真实索引提交。 */
void write(const QString& path, const QByteArray& bytes)
{
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    check(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit(), "publish fixture");
}
/** @brief 核实已知测试文件的完整内容。 */
QByteArray contents(const QString& path)
{
    QFile file(path);
    check(file.open(QIODevice::ReadOnly), "read fixture");
    return file.readAll();
}
/** @brief 以宿主目录写锁持有者的身份中断；故意不执行任何析构和清理。 */
void interrupt(const QDir& root, const QString& window)
{
    const auto index = root.filePath("extensions.json"), path = root.filePath("session.yaml");
    QLockFile lock(root.filePath("catalog.lock"));
    lock.setStaleLockTime(0);
    check(lock.tryLock(), "catalog lock");
    write(index, oldIndex);
    write(path, oldWorkspace);
    Publication op;
    check(op.begin(root, sha256(oldIndex), sha256(newIndex)).hasValue(), "record");
    const auto rollback = normalized(oldWorkspace);
    check(op.bind(path, newWorkspace.toStdString(), rollback.toStdString()).hasValue(), "bind");
    check(!op.verify().hasValue() && !writableIndex(root).hasValue(), "pending write gate");
    const auto save = [&](const QByteArray& bytes) {
        const auto disk = readConfigurationFile(path).value();
        const auto target = parseConfiguration(bytes.toStdString()).value();
        const auto result = commitParsedConfigurationFile(path, target, disk.version).value();
        check(result.outcome == FileCommitOutcome::Committed && result.disk.text == bytes.toStdString(), "save target");
    };
    if (window != "prepared") {
        save(newWorkspace);
        check(op.verify().hasValue(), "saved");
        if (window == "published") write(index, newIndex);
        if (window == "rollback") save(rollback);
    }
    std::cout << " index=" << sha256(contents(index)).toStdString()
              << " workspace=" << sha256(contents(path)).toStdString() << " receipt=pending" << std::endl;
    std::_Exit(51);
}

/** @brief 完整工作台直接走宿主恢复入口；独立 Qt 构建在同样的锁下调用日志实现。 */
Result<void> recover(const QDir& root, const QString& path)
{
#ifdef PLUGIN_RUNTIME_TEST_HOST_CATALOG
    return extensions::Catalog(root.path()).recover(path);
#else
    QLockFile lock(root.filePath("catalog.lock"));
    lock.setStaleLockTime(0);
    check(lock.tryLock(), "reclaim catalog lock");
    return recoverPublication(root, path);
#endif
}

/** @brief 将唯一安装选择装配到真实内核，核实生效配置、激活次数、稳定操作与静止回执。 */
void verifyRunning(const QDir& root, const QByteArray& index, const QByteArray& workspace)
{
    const auto entries = QJsonDocument::fromJson(index).object().value("extensions").toArray();
    check(entries.size() == 1, "duplicate install");
    const auto package = entries.first().toObject();
    const auto id = package.value("pluginId").toString().toStdString();
    const auto module = package.value("moduleId").toString().toStdString();
    const auto version = package.value("version").toString();
#ifdef PLUGIN_RUNTIME_TEST_HOST_CATALOG
    const auto installed = extensions::Catalog(root.path()).installed().value();
    check(installed.size() == 1 && installed.first().version == version && installed.first().moduleId.toStdString() == module &&
          installed.first().pluginId.toStdString() == id, "catalog did not accept the recovered release");
#else
    (void)root;
#endif
    const auto scheduler = std::make_shared<testing::FakeScheduler>();
    const auto kernel = std::make_shared<Kernel>(scheduler);
    int starts = 0, cleanups = 0;
    std::string applied;
    auto runtime = kernel->registerPlugin(id, [&](Context context) {
        ++starts;
        applied = context.config();
        check(context.onCleanup([&](CleanupContext) {
            ++cleanups;
            return completedTask();
        }).hasValue(), "register cleanup");
        return completedTask();
    }).value();
    const auto validate = [](const std::string&) { return Result<void>::success(); };
    auto definitions = ConfigurationDefinitions::create({{{id, {}, validate, {module, "module.json"}}, runtime}}).value();
    const auto target = definitions->validate(parseConfiguration(workspace.toStdString()).value()).value();
    ConfigurationCoordinator coordinator(scheduler, KernelReconcileDriver::configured(scheduler, kernel, definitions));
    const auto accepted = coordinator.accept(target, 0).value();
    const auto steps = scheduler->runUntilIdle().value();
    check(accepted.settled.isReady(), "configuration receipt missing");
    const auto report = accepted.settled.tryResult()->value();
    const auto snapshot = coordinator.snapshot().value();
    check(report.outcome == PlanOutcome::Applied && report.entries.size() == 1 && report.errors.empty() &&
          report.entries.front().status == EntryStatus::Applied && report.revision == accepted.revision &&
          snapshot.running.size() == 1 && starts == 1 && cleanups == 0, "configuration must settle and activate exactly once");
    const auto& entry = snapshot.running.front();
    const auto expected = version == "1.0.0" ? "{\"edition\":1}" : "{\"edition\":2}";
    check(entry.state == InstanceState::Active && applied == expected && entry.configuration.config == applied &&
          entry.configuration.module == module && entry.configuration.plugin == id, "running selection");
    const auto operation = kernel->findInstance(entry.instance).value().operation().value();
    check(operation.target.isReady() && operation.target.tryResult()->value().outcome == StableOutcome::Active &&
          operation.instance == entry.instance && operation.target.tryResult()->value().epoch == entry.epoch,
          "wrong activation receipt");
    const auto drain = [&](const Task<CleanupReport>& task) {
        scheduler->runUntilIdle().value();
        check(task.isReady() && task.tryResult()->value().quiescent && task.tryResult()->value().errors.empty(),
              "shutdown incomplete");
    };
    drain(coordinator.close());
    drain(kernel->close());
    check(cleanups == 1 && starts == 1, "duplicate runtime work");
    std::cout << " version=" << version.toStdString() << " owner_step=" << steps
              << " instance=" << entry.instance.value() << " epoch=" << entry.epoch << " operation=" << operation.id.value()
              << " activations=" << starts << " cleanups=" << cleanups << " receipt=active quiescent=1" << std::endl;
}

/** @brief 每次恢复从未持有事务对象的新进程出发，复查时不允许同内容的重复写入。 */
void probe(const QDir& root, const QString& window, const QString& phase)
{
    if (phase == "interrupt") interrupt(root, window);
    const auto index = root.filePath("extensions.json"), path = root.filePath("session.yaml");
    const bool first = phase == "recover";
    const bool published = window == "published";
    const auto expected = published ? newWorkspace : window == "rollback" ? normalized(oldWorkspace) : oldWorkspace;
    check(writableIndex(root).hasValue() == !first, "unexpected pending record");
    if (first)
        check(!recover(root, root.filePath("other.yaml")).hasValue(), "wrong workspace");
    if (first && window == "conflict") {
        const auto pending = root.filePath("catalog.pending.json");
        const auto record = contents(pending);
        write(path, "user edit");
        check(!recover(root, path).hasValue() && contents(path) == "user edit", "external change kept");
        write(path, newWorkspace);
        write(index, "other selection");
        check(!recover(root, path).hasValue() && contents(index) == "other selection", "index conflict");
        write(index, oldIndex);
        check(!writableIndex(root).hasValue() && contents(pending) == record, "conflict must retain journal");
    }
    const auto indexMarker = restart_test::markFile(index);
    const auto workspaceMarker = restart_test::markFile(path);
    check(recover(root, path).hasValue() && writableIndex(root).hasValue(), "recover");
    const auto selected = contents(index), actual = contents(path);
    check(selected == (published ? newIndex : oldIndex) && QFileInfo(index).lastModified() == indexMarker,
          "installation selection changed");
    check(actual == expected, "workspace selection");
    if (!first || (window != "saved" && window != "conflict"))
        check(QFileInfo(path).lastModified() == workspaceMarker, "unnecessary workspace rewrite");
    std::cout << " index=" << sha256(selected).toStdString() << " workspace=" << sha256(actual).toStdString();
    verifyRunning(root, selected, actual);
}

/** @brief 回滚会持久化旧的已接受目标，其规范化字节可能与安装前含注释的文件不同。 */
void savedRollback()
{
    QTemporaryDir temporary;
    check(temporary.isValid(), "temporary directory");
    const QDir root(temporary.path());
    const auto path = root.filePath("session.yaml"), index = root.filePath("extensions.json");
    const auto previous = plugin_runtime::loader::parseConfiguration(oldWorkspace.toStdString());
    check(previous.hasValue(), "parse previous workspace");
    const auto rollback = QByteArray::fromStdString(previous.value().normalizedYaml());
    check(rollback != oldWorkspace && rollback != newWorkspace, "rollback has distinct bytes");
    for (const bool interrupted : {false, true}) {
        write(index, oldIndex);
        write(path, oldWorkspace);
        Publication op;
        check(op.begin(root, sha256(oldIndex), sha256(newIndex)).hasValue(), "prepare rollback");
        check(op.bind(path, newWorkspace.toStdString(), rollback.toStdString()).hasValue(), "bind rollback");
        write(path, newWorkspace);
        check(op.verify().hasValue() && !op.abort().hasValue(), "new target still needs rollback");
        write(path, rollback + "\n");
        check(!op.abort().hasValue() && !recoverPublication(root, path).hasValue() &&
              contents(path) == rollback + "\n", "even equivalent external edits must be retained");
        write(path, rollback);
        check(!op.verify().hasValue(), "a rolled back workspace cannot publish a new index");
        if (interrupted) {
            write(index, newIndex);
            check(!recoverPublication(root, path).hasValue(), "published index requires the new target");
            write(index, oldIndex);
            check(recoverPublication(root, path).hasValue(), "recover after rollback save");
        } else {
            check(op.abort().hasValue(), "release after rollback save");
        }
        check(writableIndex(root).hasValue() && contents(path) == rollback && contents(index) == oldIndex,
              "completed rollback must unblock the catalog without rewriting the workspace");
    }
}

/** @brief 验证首次安装、重试、正常提交及被外部改写的日志。 */
void boundaries()
{
    QTemporaryDir temporary;
    check(temporary.isValid(), "temporary directory");
    QDir root(temporary.path());
    const auto file = root.filePath("session.yaml"), index = root.filePath("extensions.json");
    Publication cancelled;
    check(!cancelled.begin(root, sha256(oldIndex), sha256(newIndex)).hasValue(), "stale index");
    check(cancelled.begin(root, {}, sha256(newIndex)).hasValue(), "first install");
    check(cancelled.abort().hasValue() && !cancelled.verify().hasValue(), "cancel");
    Publication before;
    check(before.begin(root, {}, sha256(newIndex)).hasValue(), "retry");
    check(before.bind(file, newWorkspace.toStdString()).hasValue(), "first save");
    write(file, newWorkspace);
    check(!before.abort().hasValue(), "cannot cancel a changed workspace");
    check(recoverPublication(root, file).hasValue(), "recover empty workspace");
    check(contents(file) == plugin_runtime::loader::emptyWorkspaceYaml, "newly saved workspace reset");
    Publication committed;
    check(committed.begin(root, {}, sha256(newIndex)).hasValue(), "prepare commit");
    check(committed.verify().hasValue() && !committed.finish().hasValue(), "not yet published");
    write(index, newIndex);
    check(committed.finish().hasValue(), "finish after publish");
    write(root.filePath("catalog.pending.json"), "{}");
    check(!recoverPublication(root, file).hasValue() && !writableIndex(root).hasValue(), "retain malformed record");
}
}
/** @brief 子进程测试中断，父进程检查结果。 */
int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    try {
        if (!restart_test::replay("install", {"prepared", "saved", "published", "rollback", "conflict"}, probe))
            return EXIT_SUCCESS;
        savedRollback();
        boundaries();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
