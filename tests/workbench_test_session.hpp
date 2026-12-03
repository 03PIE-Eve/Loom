/** @file workbench_test_session.hpp
 * @brief 成品工作台和其子进程共享独立 Windows 登录会话，避开操作者的凭据存储。
 */
#pragma once
#include "platform_update_win.hpp"
#include <wincred.h>
#include <iostream>
#include <optional>

namespace plugin_runtime::test {
// 仅查询当前登录会话是否具有凭据集。整个探针以同样的本机文件权限在隔离会话中重开。
inline std::optional<int> isolatedWorkbenchSession(int& argc, char** argv)
{
    constexpr char marker[] = "--plugin_runtime-isolated-test-session";
    const bool relaunched = argc > 1 && std::string(argv[argc - 1]) == marker;
    if (relaunched) argv[--argc] = nullptr;
    DWORD types[CRED_TYPE_MAXIMUM]{};
    if (!CredGetSessionTypes(CRED_TYPE_MAXIMUM, types) && GetLastError() == ERROR_NO_SUCH_LOGON_SESSION)
        return std::nullopt;
    if (relaunched) {
        std::cerr << "The isolated workbench process still has access to a credential set.\n";
        return 1;
    }
    using namespace workbench::win_update;
    auto image = processImage(GetCurrentProcess());
    std::wstring command = GetCommandLineW();
    command += L" --plugin_runtime-isolated-test-session";
    STARTUPINFOW startup{};
    GetStartupInfoW(&startup);
    PROCESS_INFORMATION process{};
    const Handle lifetime(CreateJobObjectW(nullptr, nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!lifetime || !SetInformationJobObject(lifetime.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
        return 1;
    auto environment = GetEnvironmentStringsW();
    if (!environment) return 1;
    const auto started = CreateProcessWithLogonW(L"WorkbenchHostFixture", L".", nullptr, LOGON_NETCREDENTIALS_ONLY,
        image.c_str(), command.data(), CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW | CREATE_SUSPENDED, environment, nullptr,
        &startup, &process);
    const auto error = started ? ERROR_SUCCESS : GetLastError();
    FreeEnvironmentStringsW(environment);
    if (!started) {
        std::cerr << "Could not start the isolated workbench process (" << error << ").\n";
        return 1;
    }
    const Handle thread(process.hThread), child(process.hProcess);
    if (!AssignProcessToJobObject(lifetime.get(), child.get()) || ResumeThread(thread.get()) == DWORD(-1)) {
        TerminateProcess(child.get(), 1);
        std::cerr << "Could not bind the isolated workbench process to the test lifetime.\n";
        return 1;
    }
    DWORD status = 1;
    if (WaitForSingleObject(child.get(), INFINITE) != WAIT_OBJECT_0 || !GetExitCodeProcess(child.get(), &status))
        return 1;
    return static_cast<int>(status);
}
} // namespace plugin_runtime::test
