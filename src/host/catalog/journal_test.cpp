/** @file journal_test.cpp
 * @brief 跨进程中断安装事务，验证按原始字节恢复和外部写入保护。
 */
#include "journal.hpp"
#include <plugin_runtime/loader/yaml.hpp>
#include <QCoreApplication>
#include <QFile>
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryDir>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace {
using namespace plugin_runtime::extensions::detail;
const QByteArray oldIndex = "initial-index";
const QByteArray newIndex = "published-index";
const QByteArray oldWorkspace = QByteArray("# before\r\n") + plugin_runtime::loader::emptyWorkspaceYaml;
const QByteArray newWorkspace = QByteArray("# after\n") + plugin_runtime::loader::emptyWorkspaceYaml;

/** @brief 保留出错的断言用于 CI 诊断。 */
void check(bool ok, const char* label)
{
    if (!ok) throw std::runtime_error(label);
}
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
/** @brief 在不同阶段直接终止子进程，不运行任何析构器或清理。 */
void interrupt(const QDir& root, const QString& stage)
{
    const auto path = root.filePath("session.yaml");
    Publication op;
    check(op.begin(root, sha256(oldIndex), sha256(newIndex)).hasValue(), "record");
    check(op.bind(path, newWorkspace.toStdString()).hasValue(), "bind");
    check(!op.verify().hasValue(), "cannot publish before save");
    check(!writableIndex(root).hasValue(), "pending write gate");
    if (stage == "prepared") std::_Exit(51);
    write(path, newWorkspace);
    check(op.verify().hasValue(), "saved");
    if (stage == "saved") std::_Exit(51);
    write(root.filePath("extensions.json"), newIndex);
    std::_Exit(51);
}
/** @brief 在三个关键阶段重启，按目录版本决定配置版本。 */
void restart(const QString& stage)
{
    QTemporaryDir temporary;
    check(temporary.isValid(), "temporary directory");
    const QDir root(temporary.path());
    const auto index = root.filePath("extensions.json"), path = root.filePath("session.yaml");
    write(index, oldIndex);
    write(path, oldWorkspace);
    check(QProcess::execute(QCoreApplication::applicationFilePath(), {root.path(), stage}) == 51, "simulated crash");
    check(!writableIndex(root).hasValue(), "must resolve interrupted operation");
    check(!recoverPublication(root, root.filePath("other.yaml")).hasValue(), "wrong workspace");
    if (stage == "saved") {
        write(path, "user edit");
        check(!recoverPublication(root, path).hasValue() && contents(path) == "user edit", "external change kept");
        write(path, newWorkspace);
        write(index, "other selection");
        check(!recoverPublication(root, path).hasValue() && contents(index) == "other selection", "index conflict");
        write(index, oldIndex);
    }
    check(recoverPublication(root, path).hasValue(), "recover");
    check(writableIndex(root).hasValue() && recoverPublication(root, path).hasValue(), "idempotence");
    check(contents(index) == (stage == "published" ? newIndex : oldIndex), "installation selection");
    check(contents(path) == (stage == "published" ? newWorkspace : oldWorkspace), "workspace selection");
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
        const auto args = app.arguments();
        if (args.size() == 3) interrupt(QDir(args[1]), args[2]);
        for (const auto* stage : {"prepared", "saved", "published"}) restart(stage);
        savedRollback();
        boundaries();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
