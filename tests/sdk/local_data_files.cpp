/** @file local_data_files.cpp
 * @brief 在隔离目录核对本机数据句柄、文件身份及共享限制。
 */
#include <plugin_runtime/module/qt_local_data_files.hpp>
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

namespace {
using namespace plugin_runtime::module::local_data;

/** @brief 断言一次文件操作的结果。 */
void check(bool value, const char* reason)
{
    if (!value) throw std::runtime_error(reason);
}

/** @brief 确认有歧义或被占用的目标抛出异常。 */
template<class F>
void rejected(F operation, const char* reason)
{
    try { operation(); }
    catch (const std::runtime_error&) { return; }
    throw std::runtime_error(reason);
}

/** @brief 在指定目录检查祖先固定、共享限制、硬链接及按句柄删除。 */
void exercise(const QString& root)
{
    DirectoryPins pins;
    check(pins.hold(root) && !pins.hold(root + "/missing"), "bad directory discovery");
    rejected([] { fixedDrivePath("relative"); }, "relative path accepted");
    rejected([&] { fixedDrivePath(root.left(3)); }, "drive root accepted");
    rejected([&] { fixedDrivePath(root + ":stream"); }, "alternate stream accepted");
    rejected([&] { pins.hold(root + "/name."); }, "ambiguous name accepted");
    rejected([&] { nativeFilePath(root + "/name /file"); }, "ambiguous ancestor accepted");
    rejected([&] { nativeFilePath(root + "/other/../file"); }, "unresolved traversal accepted");
    rejected([&] { nativeFilePath("//server/share/file"); }, "network path accepted");

    const auto path = root + "/record";
    QFile fixture(path);
    check(fixture.open(QIODevice::WriteOnly | QIODevice::NewOnly) &&
          fixture.write("expected") == 8, "failed to write fixture");
    fixture.close();
    const auto link = root + "/second";
    check(CreateHardLinkW(nativeFilePath(link).toStdWString().c_str(),
                          nativeFilePath(QDir::toNativeSeparators(path)).toStdWString().c_str(), nullptr) != 0,
          "cannot create isolated hard link");
    rejected([&] { openFile(path, true); }, "multi-link file accepted");
    check(QFile::remove(link), "cannot release isolated hard link");

    auto reader = openFile(path, false);
    check(bool(reader), "record missing");
    const auto previous = information(reader, path, false);
    rejected([&] { openFile(path, true); }, "reader was bypassed");
    reader.reset();
    auto owned = openFile(path, true);
    check(owned && sameFile(previous, information(owned, path, false)) &&
          readBytes(owned, 9, path) == "expected", "file changed between opens");
    requestDisposition(owned);
    check(!owned && !fixture.exists() && !openFile(path, true), "record survived");
    requestDisposition(owned);
}
} // namespace

/** @brief 用同一组检查对照普通目录和超过 MAX_PATH 的多级中文目录。 */
int main(int argc, char** argv)
{
    QCoreApplication application(argc, argv);
    try {
        QTemporaryDir tmp;
        check(tmp.isValid(), "temporary profile unavailable");
        exercise(tmp.path());
        auto root = tmp.path();
        while (root.size() < 300) root += '/' + QString(60, QChar(u'库'));
        check(QDir().mkpath(root), "long directory fixture failed");
        exercise(root);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
    return 0;
}
