/** @file config_store.cpp
 * @brief 用真实 Qt 文件事务验证 Store 写入、冲突决策、锁失败、退出刷新和中断后冷重开。
 */
#include "restart_process.hpp"
#include <plugin_runtime/loader/qt_store.hpp>
#include <plugin_runtime/qt/scheduler.hpp>
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QObject>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

using namespace plugin_runtime;
using namespace plugin_runtime::loader;
using plugin_runtime::testing::FakeScheduler;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string(#x) + " at " + std::to_string(__LINE__)); } while (false)
/** @brief 冷重开时从磁盘原文重新解析和校验，不能复用旧进程内的候选。 */
std::shared_ptr<const ValidatedCandidate> validated(const std::string& yaml)
{
    return std::make_shared<const ValidatedCandidate>(validateCandidate(parseConfiguration(yaml).value(),
        {{"demo", {}, [](const std::string&) { return Result<void>::success(); }}}).value());
}
/** @brief 生成真实验证过的规范目标。 */
std::shared_ptr<const ValidatedCandidate> target(const std::string& text)
{
    return validated("formatVersion: 1\nplugins: [{id: notes, plugin: demo, config: '" + text + "'}]");
}
/** @brief 模拟非协作外部编辑，不使用 Store 基线。 */
void externalWrite(const QString& path, const std::string& text)
{
    QFile file(path);
    CHECK(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    CHECK(file.write(text.data(), static_cast<qint64>(text.size())) == static_cast<qint64>(text.size()));
    file.close(); CHECK(file.error() == QFileDevice::NoError);
}
/** @brief 每项测试只操作专属临时目录，创建 Store 前真实读取初始磁盘基线。 */
struct Scenario {
    QTemporaryDir directory;
    QString path = directory.filePath(QString::fromUtf8("配置.yaml"));
    std::shared_ptr<FakeScheduler> scheduler = std::make_shared<FakeScheduler>();
    std::shared_ptr<QtConfigurationWriter> writer = std::make_shared<QtConfigurationWriter>(path);
    ConfigurationStore store{scheduler, writer, readConfigurationFile(path).value()};
    /** @brief 每个实例均要求实际可用的目录。 */
    Scenario() { CHECK(directory.isValid()); }
    /** @brief FIFO 只控制 Store 调度，真正 I/O 使用生产 Qt 后端。 */
    void pump() { scheduler->runUntilIdle().value(); }
    /** @brief 显式排空后才关闭 scheduler。 */
    void close() { auto task = store.close(); pump(); CHECK(task.tryResult()->hasValue()); scheduler->close(); }
};
/** @brief 保存任务先返回，泵送后文件与历史保存状态一起推进；close 自动保存未排队最新目标。 */
void persist()
{
    Scenario scene;
    auto first = target("one"); scene.store.track(first, 1).value(); auto saved = scene.store.save(1).value();
    CHECK(!saved.isReady() && !QFile::exists(scene.path)); scene.pump();
    CHECK(saved.tryResult()->value().outcome == SaveOutcome::Written);
    auto state = scene.store.snapshot().value();
    CHECK(!state.dirty && state.persistedRevision == 1 && state.persisted == first);
    CHECK(readConfigurationFile(scene.path).value().version.sha256 == state.baseline->version.sha256);
    auto same = scene.store.save(1).value(); scene.pump(); CHECK(same.tryResult()->value().outcome == SaveOutcome::Unchanged);
    auto second = target("two"); scene.store.track(second, 2).value(); scene.close();
    CHECK(readConfigurationFile(scene.path).value().text == second->source().normalizedYaml());
    CHECK(scene.store.snapshot().value().persistedRevision == 2 && saved.tryResult()->value().revision == 1);
    CHECK(!QFile::exists(scene.path + QStringLiteral(".cordis.lock")));
}
/** @brief 外部非法 YAML 不被保存覆盖，显式 rebase 后新保存才可使用外部版本。 */
void conflict()
{
    Scenario scene;
    scene.store.track(target("one"), 1).value(); scene.store.save(1).value(); scene.pump();
    auto baseline = scene.store.snapshot().value().baseline;
    const std::string external = "# external\nplugins: [incomplete";
    externalWrite(scene.path, external);
    auto next = target("two"); scene.store.track(next, 2).value(); auto saved = scene.store.save(2).value(); scene.pump();
    CHECK(saved.tryResult()->value().outcome == SaveOutcome::Conflict && saved.tryResult()->value().external->text == external);
    CHECK(scene.store.snapshot().value().baseline == baseline && scene.store.snapshot().value().persistedRevision == 1);
    CHECK(scene.store.snapshot().value().desired == next && scene.store.snapshot().value().dirty);
    CHECK(readConfigurationFile(scene.path).value().text == external);
    scene.store.rebase(readConfigurationFile(scene.path).value(), 2).value();
    auto retry = scene.store.save(2).value(); scene.pump();
    CHECK(retry.tryResult()->value().outcome == SaveOutcome::Written && !scene.store.snapshot().value().dirty);
    CHECK(saved.tryResult()->value().external->text == external); scene.close();
}
/** @brief 真实锁占用使保存失败，保留 dirty 和基线；释放后可重试同一目标修订。 */
void failure()
{
    Scenario scene;
    scene.store.track(target("locked"), 1).value();
    std::optional<Task<SaveReport>> first;
    {
        QLockFile lock(scene.path + QStringLiteral(".cordis.lock"));
        lock.setStaleLockTime(0); CHECK(lock.tryLock(0));
        first = scene.store.save(1).value(); scene.pump();
        CHECK(first->tryResult()->value().outcome == SaveOutcome::Failed && first->tryResult()->value().error->code == ErrorCode::ConfigConflict);
        CHECK(scene.store.snapshot().value().dirty && !scene.store.snapshot().value().persistedRevision && !QFile::exists(scene.path));
    }
    auto retry = scene.store.save(1).value(); scene.pump();
    CHECK(retry.tryResult()->value().outcome == SaveOutcome::Written && first->tryResult()->value().outcome == SaveOutcome::Failed);
    scene.close();
}
/** @brief 两个独立进程只共享磁盘文件和旧基线摘要。草稿由宿主持久化，不假设 Store 会恢复内存。 */
void saveWorker(const std::string& window, bool reopen, const std::string& oldHash, const std::string& draftHash)
{
    const auto root = restart_test::sandbox();
    const auto path = root.filePath(QStringLiteral("config.yaml"));
    const auto draftPath = root.filePath(QStringLiteral("draft.yaml"));
    const auto disk = readConfigurationFile(path).value();
    const auto draft = readConfigurationFile(draftPath).value();
    CHECK(draft.version.sha256 == draftHash && draft.text == target("draft")->source().normalizedYaml());
    const auto desired = validated(draft.text);
    const auto old = target("saved")->source().normalizedYaml();
    const std::string external = "# external\r\n" + old;
    const bool committed = window == "committed";
    const bool conflict = window == "conflict";
    CHECK(window == "queued" || committed || conflict);
    const auto& expected = committed ? draft.text : conflict ? external : old;
    CHECK(disk.text == (reopen ? expected : old));
    if (!reopen || window == "queued") CHECK(disk.version.sha256 == oldHash);
    else CHECK(disk.version.sha256 != oldHash);
    auto scheduler = std::make_shared<FakeScheduler>();
    ConfigurationStore store(scheduler, std::make_shared<QtConfigurationWriter>(path),
                             {{disk.version.path, true, oldHash}, old});
    store.track(desired, 2).value();
    auto save = store.save(2).value();
    CHECK(!save.isReady() && store.snapshot().value().queuedWrites == 1);
    std::cout << "save run=" << root.dirName().toStdString()
              << " window=" << window << " pid=" << QCoreApplication::applicationPid()
              << " phase=" << (reopen ? "reopen" : "interrupt") << " baseline=" << oldHash
              << " draft=" << draftHash;
    if (!reopen) {
        if (conflict) externalWrite(path, external);
        // 同步 Qt 后端在第一个 owner 工作项内完成文件事务，第二项才交付回执。
        if (committed || conflict) CHECK(scheduler->runOne().value());
        const auto state = store.snapshot().value();
        CHECK(state.writing == (committed || conflict) && state.dirty && !state.persistedRevision);
        CHECK(!save.isReady() && scheduler->pending() == 1);
        const auto actual = readConfigurationFile(path).value();
        CHECK(actual.text == expected && state.baseline->version.sha256 == oldHash);
        std::cout << " owner_step=" << (state.writing ? 1 : 0) << " disk=" << actual.version.sha256
                  << " receipt=pending" << std::endl;
        std::_Exit(42);
    }

    const auto marker = restart_test::markFile(path);
    const auto duplicate = store.save(2).value();
    auto steps = scheduler->runUntilIdle().value();
    CHECK(save.isReady() && save.tryResult() == duplicate.tryResult());
    if (committed || conflict) {
        // 即便磁盘已经是草稿内容，旧基线仍须先产生冲突，不能抢先按同内容结算。
        const auto report = save.tryResult()->value();
        CHECK(report.outcome == SaveOutcome::Conflict && report.error && report.error->code == ErrorCode::ConfigConflict);
        CHECK(report.external && report.external->text == expected && QFileInfo(path).lastModified() == marker);
        const auto stale = store.snapshot().value();
        CHECK(stale.desired == desired && stale.dirty && !stale.persistedRevision);
        CHECK(stale.baseline->version.sha256 == oldHash && stale.external == report.external);
        CHECK(readConfigurationFile(path).value().text == expected);
        store.rebase(*report.external, 2).value();
        save = store.save(2).value();
        steps += scheduler->runUntilIdle().value();
    }
    CHECK(save.isReady() && save.tryResult()->value().revision == 2);
    CHECK(save.tryResult()->value().outcome == (committed ? SaveOutcome::Unchanged : SaveOutcome::Written));
    if (committed) CHECK(QFileInfo(path).lastModified() == marker);
    const auto saved = restart_test::markFile(path);
    const auto replay = store.save(2).value();
    const auto closed = store.close();
    steps += scheduler->runUntilIdle().value();
    CHECK(replay.isReady() && replay.tryResult()->value().outcome == SaveOutcome::Unchanged);
    CHECK(closed.isReady() && closed.tryResult()->hasValue() && scheduler->pending() == 0);
    const auto final = store.snapshot().value();
    CHECK(final.closed && !final.dirty && !final.writing && !final.queuedWrites && final.persistedRevision == 2);
    CHECK(final.persisted == desired && final.baseline->version.sha256 == draftHash);
    CHECK(QFileInfo(path).lastModified() == saved && readConfigurationFile(path).value().text == draft.text);
    CHECK(readConfigurationFile(draftPath).value().text == draft.text);
    scheduler->close();
    std::cout << " owner_step=" << steps << " disk=" << disk.version.sha256 << " conflict=" << (committed || conflict)
              << " receipt=" << (committed ? "Unchanged" : "Written") << " replay=Unchanged final=" << draftHash << '\n';
}

/** @brief 每个窗口从独占目录启动两个子进程，严格区分预期中断、子进程异常和恢复成功。 */
void interruptedSave()
{
    for (const auto* window : {"queued", "committed", "conflict"}) {
        QTemporaryDir directory(QDir::temp().filePath(QStringLiteral("loom-XXXXXX")));
        CHECK(directory.isValid());
        const auto seed = [&](const QString& name, const std::string& content) {
            const auto path = directory.filePath(name);
            const auto missing = readConfigurationFile(path).value();
            const auto result = commitConfigurationFile(path, *target(content), missing.version).value();
            CHECK(result.outcome == FileCommitOutcome::Committed);
            return QString::fromStdString(result.disk.version.sha256);
        };
        const auto old = seed(QStringLiteral("config.yaml"), "saved");
        const auto draft = seed(QStringLiteral("draft.yaml"), "draft");
        const auto draftPath = directory.filePath(QStringLiteral("draft.yaml"));
        const auto marker = restart_test::markFile(draftPath);
        for (const bool reopen : {false, true}) {
            restart_test::child(directory.path(), {reopen ? "--reopen" : "--interrupt", window, old, draft},
                                reopen ? 0 : 42);
            CHECK(QFileInfo(draftPath).lastModified() == marker);
            CHECK(QDir(directory.path()).entryList(QDir::Files | QDir::Hidden).size() == 2);
        }
    }
}

/** @brief 使用生产 QtScheduler 保持事件循环，最后一个目标落盘并收到回执后才停止 scheduler。 */
void qtShutdown()
{
    QTemporaryDir directory; CHECK(directory.isValid());
    const auto path = directory.filePath(QStringLiteral("exit.yaml"));
    auto scheduler = std::make_shared<plugin_runtime::qt::QtScheduler>();
    auto writer = std::make_shared<QtConfigurationWriter>(path);
    ConfigurationStore store(scheduler, writer, readConfigurationFile(path).value());
    auto desired = target("exit"); store.track(desired, 5).value();
    auto close = store.close(); CHECK(!close.isReady() && !QFile::exists(path));
    QEventLoop loop;
    QTimer deadline; deadline.setSingleShot(true);
    QObject::connect(&deadline, &QTimer::timeout, &loop, &QEventLoop::quit);
    auto receipt = close.thenOn(scheduler, [&](const Result<void>&) { loop.quit(); });
    deadline.start(5000); loop.exec();
    CHECK(receipt.isReady() && receipt.tryResult()->hasValue() && close.tryResult()->hasValue());
    CHECK(store.snapshot().value().closed && store.snapshot().value().persistedRevision == 5 && !store.snapshot().value().dirty);
    CHECK(readConfigurationFile(path).value().text == desired->source().normalizedYaml());
    scheduler->close().value();
}
/** @brief 控制台 Qt 应用即可执行，无桌面窗口和人工验收替代。 */
int main(int argc, char** argv)
{
    try {
        QCoreApplication app(argc, argv);
        if (argc == 5 && (std::string(argv[1]) == "--interrupt" || std::string(argv[1]) == "--reopen")) {
            saveWorker(argv[2], std::string(argv[1]) == "--reopen", argv[3], argv[4]);
            return EXIT_SUCCESS;
        }
        if (argc != 2) return EXIT_FAILURE;
        const std::string name = argv[1];
        if (name == "persist") persist();
        else if (name == "conflict") conflict();
        else if (name == "failure") failure();
        else if (name == "interrupted_save") interruptedSave();
        else if (name == "shutdown") qtShutdown();
        else return EXIT_FAILURE;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return EXIT_FAILURE; }
    return EXIT_SUCCESS;
}
