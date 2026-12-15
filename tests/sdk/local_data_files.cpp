#include <plugin_runtime/module/qt_local_data_files.hpp>
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

namespace {
using namespace plugin_runtime::module::local_data;

void check(bool value, const char* reason)
{
    if (!value) throw std::runtime_error(reason);
}

template<class F>
void rejected(F operation, const char* reason)
{
    try { operation(); }
    catch (const std::runtime_error&) { return; }
    throw std::runtime_error(reason);
}

void exercise()
{
    QTemporaryDir tmp;
    check(tmp.isValid(), "temporary profile unavailable");
    const auto root = fixedDrivePath(tmp.path());
    DirectoryPins pins;
    check(pins.hold(root) && !pins.hold(root + "/missing"), "bad directory discovery");
    rejected([] { fixedDrivePath("relative"); }, "relative path accepted");
    rejected([&] { fixedDrivePath(root.left(3)); }, "drive root accepted");
    rejected([&] { fixedDrivePath(root + ":stream"); }, "alternate stream accepted");
    rejected([&] { pins.hold(root + "/name."); }, "ambiguous name accepted");

    const auto path = root + "/record";
    QFile fixture(path);
    check(fixture.open(QIODevice::WriteOnly | QIODevice::NewOnly) &&
          fixture.write("expected") == 8, "failed to write fixture");
    fixture.close();
    const auto link = root + "/second";
    check(CreateHardLinkW(QDir::toNativeSeparators(link).toStdWString().c_str(),
                          QDir::toNativeSeparators(path).toStdWString().c_str(), nullptr) != 0,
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
    check(!owned && !openFile(path, true), "record survived");
    requestDisposition(owned);
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication application(argc, argv);
    try { exercise(); }
    catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
    return 0;
}
