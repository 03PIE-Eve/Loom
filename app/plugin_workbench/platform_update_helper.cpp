#include "platform_update_win.hpp"
#include <shellapi.h>
#include <shlobj.h>

namespace {
namespace distribution = plugin_runtime::workbench::distribution;
using namespace plugin_runtime::workbench::win_update;
constexpr DWORD minute = 60'000;

int fail(const std::vector<std::wstring>& arguments, UpdatePrompt prompt)
{
    const auto& text = arguments[9 + static_cast<std::size_t>(prompt)];
    MessageBoxW(nullptr, text.c_str(), arguments.back().c_str(), MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
    return 1;
}

struct SetupCleanup {
    const std::wstring path;
    ~SetupCleanup() { DeleteFileW(path.c_str()); }
};

std::wstring stagingRoot()
{
    PWSTR path = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &path))) return {};
    std::wstring root(path);
    CoTaskMemFree(path);
    root += L"\\";
    root += distribution::updateDirectory;
    const auto attributes = GetFileAttributesW(root.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_REPARSE_POINT)
        ? root : std::wstring{};
}

bool ownStage(const std::wstring& stage)
{
    const auto parent = directory(stage);
    const auto root = stagingRoot();
    if (root.empty() || _wcsicmp(parent.c_str(), root.c_str()) != 0) return false;
    const auto name = stage.substr(parent.size() + 1);
    const std::wstring prefix = distribution::handoffDirectoryPrefix;
    if (name.size() != prefix.size() + 6 || name.compare(0, prefix.size(), prefix) != 0) return false;
    constexpr wchar_t suffixCharacters[] = L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    return name.find_first_not_of(suffixCharacters, prefix.size()) == std::wstring::npos;
}

enum class InstallResult { Applied, RestartRequired, Failed };

InstallResult applySetup(const std::wstring& setup, const std::wstring& digest, const std::wstring& install)
{
    const Handle image(lockFile(setup));
    if (!image || sha256(image.get()) != digest) return InstallResult::Failed;
    const Handle installer(launch(setup, {distribution::managedUpdateArgument, L"/VERYSILENT", L"/SUPPRESSMSGBOXES", L"/NORESTART",
        L"/NOCLOSEAPPLICATIONS", L"/RESTARTEXITCODE=3010", L"/DIR=" + install}, install));
    DWORD code = 0;
    if (!installer || WaitForSingleObject(installer.get(), INFINITE) != WAIT_OBJECT_0 ||
        !GetExitCodeProcess(installer.get(), &code)) return InstallResult::Failed;
    if (code == ERROR_SUCCESS_REBOOT_REQUIRED) return InstallResult::RestartRequired;
    return code == 0 ? InstallResult::Applied : InstallResult::Failed;
}

int run(const std::vector<std::wstring>& args)
{
    if (args.size() != 10 + updatePromptCount ||
        std::any_of(args.begin() + 9, args.end(), [](const std::wstring& text) {
            return text.empty() || text.size() > maxUpdatePromptLength;
        })) return 2;
    const Handle parent(parseHandle(args[1])), admitted(parseHandle(args[2]));
    const auto image = parent ? processImage(parent.get()) : std::wstring{};
    const auto install = registeredDirectory(image, args[3]);
    const auto stage = directory(processImage(GetCurrentProcess()));
    if (!parent || !admitted || install.empty() || !ownStage(stage))
        return 2;
    const Handle stageFolder(CreateFileW(stage.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    BY_HANDLE_FILE_INFORMATION info{};
    if (!stageFolder || !GetFileInformationByHandle(stageFolder.get(), &info) ||
        !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) return 2;
    const auto setup = stage + L"\\" + setupFile;
    const SetupCleanup cleanup{setup};
    if (!SetEvent(admitted.get())) return 2;
    DWORD exitCode = 0;
    if (WaitForSingleObject(parent.get(), minute) != WAIT_OBJECT_0 ||
        !GetExitCodeProcess(parent.get(), &exitCode) || exitCode != 0)
        return fail(args, UpdatePrompt::Close);

    const Handle gate(CreateMutexW(nullptr, TRUE, distribution::updateMutex));
    if (!gate || GetLastError() == ERROR_ALREADY_EXISTS)
        return fail(args, UpdatePrompt::Busy);
    if (registeredDirectory(image, args[3]) != install)
        return fail(args, UpdatePrompt::Changed);
    const auto installed = applySetup(setup, args[5], install);
    if (installed == InstallResult::RestartRequired)
        return fail(args, UpdatePrompt::Restart);
    if (installed != InstallResult::Applied || registeredDirectory(image, args[4]) != install)
        return fail(args, UpdatePrompt::Install);

    SECURITY_ATTRIBUTES inheritable{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    const Handle ready(CreateEventW(&inheritable, TRUE, FALSE, nullptr));
    const Handle failed(CreateEventW(&inheritable, TRUE, FALSE, nullptr));
    const Handle recovery(CreateEventW(&inheritable, TRUE, FALSE, nullptr));
    if (!ready || !failed || !recovery) return 2;
    std::vector<std::wstring> relaunch{L"--update-ready-handle", handleText(ready.get()),
        L"--update-failed-handle", handleText(failed.get()), L"--update-recovery-handle", handleText(recovery.get()),
        L"--update-expected-version", args[4],
        L"--workspace", args[6]};
    if (!args[7].empty()) relaunch.insert(relaunch.end(), {L"--module", args[7]});
    if (args[8] == L"safe") relaunch.push_back(L"--safe-desktop");
    const Handle newWorkbench(launch(install + L"\\" + workbenchFile, relaunch, install, {ready.get(), failed.get(), recovery.get()}));
    if (newWorkbench) {
        const auto startup = waitForUpdateStartup(ready.get(), recovery.get(), failed.get(), newWorkbench.get(), 2 * minute);
        if (startup == UpdateStartup::Ready) return 0;
        if (startup == UpdateStartup::Recovery) return 3;
    }
    return fail(args, UpdatePrompt::Start);
}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    int count = 0;
    auto values = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!values) return 2;
    const std::vector<std::wstring> args(values, values + count);
    LocalFree(values);
    return run(args);
}
