/** @file restart_process.hpp
 * @brief 用当前测试程序的独立进程在临时目录触发中断或检验恢复。
 */
#pragma once
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

namespace restart_test {
/** @brief 报告首个不成立的进程或恢复条件。 */
inline void check(bool ok, const char* label)
{
    if (!ok) throw std::runtime_error(label);
}

/** @brief 用固定的旧时间标记原文件，使同内容的意外替换也能被发现。 */
inline QDateTime markFile(const QString& path)
{
    QFile file(path);
    check(file.exists() && file.open(QIODevice::ReadWrite), "cannot open existing probe file");
    const auto marker = QDateTime::fromSecsSinceEpoch(946684800, Qt::UTC);
    check(file.setFileTime(marker, QFileDevice::FileModificationTime), "cannot mark probe file");
    file.close();
    check(QFileInfo(path).lastModified() == marker, "probe file did not retain marker");
    return marker;
}

/** @brief 拒绝把任意崩溃、启动失败或超时当作指定窗口的中断。 */
inline void child(const QString& directory, const QStringList& arguments, int expectedCode)
{
    QProcess process;
    process.setWorkingDirectory(directory);
    process.setProcessChannelMode(QProcess::ForwardedChannels);
    process.start(QCoreApplication::applicationFilePath(), arguments);
    if (!process.waitForFinished(10000)) {
        process.kill();
        process.waitForFinished();
        throw std::runtime_error("restart probe failed to start or timed out");
    }
    check(process.exitStatus() == QProcess::NormalExit && process.exitCode() == expectedCode,
          "unexpected restart probe exit");
}

/** @brief 只允许子进程在系统临时目录下的独占夹具中读写，拒绝从仓库或用户目录直接调用。 */
inline QDir sandbox()
{
    const auto root = QDir::current();
    check(root.dirName().startsWith("loom-") && QFileInfo(root.path()).dir().canonicalPath() == QDir::temp().canonicalPath(),
          "probe requires an isolated temporary directory");
    return root;
}

/** @brief 每轮独占目录。中断、恢复和复查各自启动一次，运行编号只用于关联脱敏回执。 */
inline bool replay(const char* name, const QStringList& windows,
                   void (*probe)(const QDir&, const QString&, const QString&))
{
    const auto args = QCoreApplication::arguments();
    if (args.size() == 4 && args[1] == "--probe") {
        const auto root = sandbox();
        const auto& window = args[2];
        const auto& phase = args[3];
        check(windows.contains(window) && (phase == "interrupt" || phase == "recover" || phase == "reopen"),
              "unknown recovery probe");
        std::cout << name << " run=" << root.dirName().toStdString() << " pid=" << QCoreApplication::applicationPid()
                  << " window=" << window.toStdString() << " phase=" << phase.toStdString() << std::flush;
        probe(root, window, phase);
        return false;
    }
    check(args.size() == 1 || (args.size() == 3 && args[1] == "--repeat"), "usage: [--repeat count]");
    const int repeat = args.size() == 1 ? 1 : args[2].toInt();
    check(repeat > 0, "expected positive repeat count");
    for (int i = 0; i < repeat; ++i) {
        for (const auto& window : windows) {
            QTemporaryDir directory(QDir::temp().filePath("loom-XXXXXX"));
            check(directory.isValid(), "create recovery sandbox");
            child(directory.path(), {"--probe", window, "interrupt"}, 51);
            child(directory.path(), {"--probe", window, "recover"}, 0);
            child(directory.path(), {"--probe", window, "reopen"}, 0);
        }
    }
    return true;
}
}
