#include "platform_update_win.hpp"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

namespace {
using namespace plugin_runtime::workbench::win_update;
const std::wstring quotedArgument = LR"(folder with spaces\\"embedded quote"\)";

void verify(bool condition, const char* description)
{
    if (!condition) throw std::runtime_error(description);
}

int child(const std::wstring& event, const std::wstring& payload)
{
    verify(payload == quotedArgument, "Windows launch changed the argument.");
    const Handle ready(parseHandle(event));
    verify(ready && SetEvent(ready.get()), "Child could not signal its inherited completion event.");
    return 0;
}

/** @brief 启动真实子进程，分别验证原就绪、原失败及新增恢复事件。 */
void verifyRelaunch(UpdateStartup expected)
{
    SECURITY_ATTRIBUTES inheritance{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    const Handle ready(CreateEventW(&inheritance, TRUE, FALSE, nullptr));
    const Handle recovery(CreateEventW(&inheritance, TRUE, FALSE, nullptr));
    const Handle failed(CreateEventW(&inheritance, TRUE, FALSE, nullptr));
    verify(ready && recovery && failed, "Could not create a completion event.");
    const auto executable = processImage(GetCurrentProcess());
    const Handle image(lockFile(executable));
    verify(image && !sha256(image.get()).empty(), "Could not pin the verified executable before launching it.");
    HANDLE selected = expected == UpdateStartup::Ready ? ready.get()
                    : expected == UpdateStartup::Recovery ? recovery.get() : failed.get();
    const Handle started(launch(executable, {handleText(selected), quotedArgument}, directory(executable), {selected}));
    verify(bool(started), "Could not launch the test startup process.");
    verify(waitForUpdateStartup(ready.get(), recovery.get(), failed.get(), started.get(), 5000) == expected,
           "Child did not report the expected workbench startup result.");
    DWORD exit = 1;
    verify(WaitForSingleObject(started.get(), 5000) == WAIT_OBJECT_0 &&
           GetExitCodeProcess(started.get(), &exit) && exit == 0, "Child failed after reporting readiness.");
    verify(parseHandle(L"1x") == nullptr && parseHandle(L"18446744073709551616") == nullptr,
           "Invalid handle values were accepted.");
}

void verifyImageLock()
{
    QTemporaryDir scratch;
    verify(scratch.isValid(), "Could not create an updater scratch directory.");
    const auto path = scratch.filePath(QStringLiteral("installer with spaces.exe"));
    QFile file(path);
    verify(file.open(QIODevice::WriteOnly) && file.write("abc") == 3, "Could not stage a digest fixture.");
    file.close();
    const auto native = QDir::toNativeSeparators(path).toStdWString();
    {
        const Handle pinned(lockFile(native));
        verify(pinned && sha256(pinned.get()) == L"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
               "Staged image did not produce the expected SHA-256.");
        verify(!regularFile(pinned.get(), 2), "Image size limit was ignored.");
        const Handle mutate(CreateFileW(native.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr));
        verify(!mutate && !DeleteFileW(native.c_str()), "Pinned installer can be modified or replaced.");
    }
    verify(QFile::remove(path), "The installer remained locked after validation.");
}
}

int wmain(int count, wchar_t** argv)
{
    try {
        if (count == 3) return child(argv[1], argv[2]);
        verify(count == 1, "Invalid test invocation.");
        verifyImageLock();
        verifyRelaunch(UpdateStartup::Ready);
        verifyRelaunch(UpdateStartup::Recovery);
        verifyRelaunch(UpdateStartup::Failed);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
