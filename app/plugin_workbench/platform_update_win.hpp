#pragma once
#include "distribution_identity.hpp"
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <cwchar>
#include <iterator>
#include <string>
#include <vector>

namespace plugin_runtime::workbench::win_update {
inline constexpr wchar_t workbenchFile[] = L"workbench.exe";
inline constexpr wchar_t helperFile[] = L"workbench-update.exe";
inline constexpr wchar_t setupFile[] = L"setup.exe";
inline constexpr unsigned long long maxSetupSize = 512ull * 1024 * 1024;
enum class UpdatePrompt { Close, Busy, Changed, Restart, Install, Start, Count };
inline constexpr auto updatePromptCount = static_cast<std::size_t>(UpdatePrompt::Count);
inline constexpr std::size_t maxUpdatePromptLength = 512;

/** @brief 新进程的确认和恢复为独立状态，退出或超时属于启动失败。 */
enum class UpdateStartup { Ready, Recovery, Failed };

/** @brief 同时等待继承事件与进程，不把提前退出或超时当作就绪。 */
inline UpdateStartup waitForUpdateStartup(HANDLE ready, HANDLE recovery, HANDLE failed, HANDLE process, DWORD timeoutMs)
{
    HANDLE completion[]{ready, recovery, failed, process};
    const auto result = WaitForMultipleObjects(4, completion, FALSE, timeoutMs);
    if (result == WAIT_OBJECT_0) return UpdateStartup::Ready;
    if (result == WAIT_OBJECT_0 + 1) return UpdateStartup::Recovery;
    return UpdateStartup::Failed;
}

class Handle {
public:
    explicit Handle(HANDLE value = nullptr) : value_(value) {}
    ~Handle() { if (*this) CloseHandle(value_); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    explicit operator bool() const { return value_ && value_ != INVALID_HANDLE_VALUE; }
    HANDLE get() const { return value_; }
private:
    HANDLE value_;
};

inline std::wstring registryValue(const wchar_t* name)
{
    DWORD bytes = 0;
    constexpr DWORD flags = RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY;
    if (RegGetValueW(HKEY_CURRENT_USER, distribution::uninstallRegistryKey, name, flags, nullptr, nullptr, &bytes) != ERROR_SUCCESS ||
        bytes == 0 || bytes > 32768 * sizeof(wchar_t)) return {};
    std::vector<wchar_t> buffer(bytes / sizeof(wchar_t) + 1, L'\0');
    if (RegGetValueW(HKEY_CURRENT_USER, distribution::uninstallRegistryKey, name, flags, nullptr, buffer.data(), &bytes) != ERROR_SUCCESS)
        return {};
    return buffer.data();
}

inline std::wstring processImage(HANDLE process)
{
    std::wstring buffer(32768, L'\0');
    DWORD length = static_cast<DWORD>(buffer.size());
    if (!QueryFullProcessImageNameW(process, 0, buffer.data(), &length)) return {};
    buffer.resize(length);
    return buffer;
}

inline std::wstring directory(const std::wstring& path)
{
    const auto slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring{} : path.substr(0, slash);
}

inline bool sameFile(const std::wstring& left, const std::wstring& right)
{
    constexpr auto share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    Handle a(CreateFileW(left.c_str(), FILE_READ_ATTRIBUTES, share, nullptr, OPEN_EXISTING, 0, nullptr));
    Handle b(CreateFileW(right.c_str(), FILE_READ_ATTRIBUTES, share, nullptr, OPEN_EXISTING, 0, nullptr));
    FILE_ID_INFO aInfo{}, bInfo{};
    return a && b && GetFileInformationByHandleEx(a.get(), FileIdInfo, &aInfo, sizeof(aInfo)) &&
        GetFileInformationByHandleEx(b.get(), FileIdInfo, &bInfo, sizeof(bInfo)) &&
        aInfo.VolumeSerialNumber == bInfo.VolumeSerialNumber &&
        std::equal(std::begin(aInfo.FileId.Identifier), std::end(aInfo.FileId.Identifier), std::begin(bInfo.FileId.Identifier));
}

inline std::wstring registeredDirectory(const std::wstring& image, const std::wstring& version)
{
    auto folder = registryValue(L"InstallLocation");
    while (!folder.empty() && (folder.back() == L'\\' || folder.back() == L'/')) folder.pop_back();
    if (folder.empty() || image.empty() || registryValue(L"DisplayVersion") != version ||
        _wcsicmp(directory(image).c_str(), folder.c_str()) != 0 ||
        !sameFile(image, folder + L"\\" + workbenchFile)) return {};
    return folder;
}

inline HANDLE lockFile(const std::wstring& path)
{
    return CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                       FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
}

inline bool regularFile(HANDLE file, unsigned long long limit)
{
    BY_HANDLE_FILE_INFORMATION info{};
    LARGE_INTEGER length{};
    return GetFileType(file) == FILE_TYPE_DISK && GetFileInformationByHandle(file, &info) &&
        !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
        GetFileSizeEx(file, &length) && length.QuadPart > 0 && static_cast<unsigned long long>(length.QuadPart) <= limit;
}

inline std::wstring sha256(HANDLE file)
{
    if (!regularFile(file, maxSetupSize)) return {};
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return {};
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::array<UCHAR, 32> digest{};
    std::array<UCHAR, 65536> chunk{};
    std::wstring result;
    if (BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) >= 0) {
        DWORD bytes = 0;
        for (;;) {
            if (!ReadFile(file, chunk.data(), static_cast<DWORD>(chunk.size()), &bytes, nullptr)) break;
            if (bytes == 0) {
                if (BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0) >= 0) {
                    constexpr wchar_t digits[] = L"0123456789abcdef";
                    for (const auto byte : digest) {
                        result.push_back(digits[byte >> 4]);
                        result.push_back(digits[byte & 15]);
                    }
                }
                break;
            }
            if (BCryptHashData(hash, chunk.data(), bytes, 0) < 0) break;
        }
        BCryptDestroyHash(hash);
    }
    BCryptCloseAlgorithmProvider(algorithm, 0);
    LARGE_INTEGER begin{};
    if (!SetFilePointerEx(file, begin, nullptr, FILE_BEGIN)) return {};
    return result;
}

inline std::wstring quote(const std::wstring& value)
{
    std::wstring output(1, L'"');
    std::size_t slashes = 0;
    for (const auto character : value) {
        if (character == L'\\') { ++slashes; continue; }
        output.append(character == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        output.push_back(character);
        slashes = 0;
    }
    output.append(slashes * 2, L'\\');
    output.push_back(L'"');
    return output;
}

inline HANDLE parseHandle(const std::wstring& text)
{
    if (text.empty() || text.find_first_not_of(L"0123456789") != std::wstring::npos) return nullptr;
    errno = 0;
    const auto number = std::wcstoull(text.c_str(), nullptr, 10);
    return errno == ERANGE || number == 0 || number >= UINTPTR_MAX
        ? nullptr : reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(number));
}

inline std::wstring handleText(HANDLE value)
{
    return std::to_wstring(reinterpret_cast<std::uintptr_t>(value));
}

inline HANDLE launch(const std::wstring& image, const std::vector<std::wstring>& args, const std::wstring& cwd,
                     std::vector<HANDLE> inherit = {})
{
    auto command = quote(image);
    for (const auto& arg : args) {
        command.push_back(L' ');
        command += quote(arg);
    }
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(STARTUPINFOW);
    DWORD flags = 0;
    SIZE_T bytes = 0;
    std::vector<unsigned char> attributes;
    if (!inherit.empty()) {
        startup.StartupInfo.cb = sizeof(STARTUPINFOEXW);
        InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
        attributes.resize(bytes);
        startup.lpAttributeList = reinterpret_cast<PPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
        if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &bytes)) return nullptr;
        if (!UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit.data(),
                                       sizeof(HANDLE) * inherit.size(), nullptr, nullptr)) {
            DeleteProcThreadAttributeList(startup.lpAttributeList);
            return nullptr;
        }
        flags = EXTENDED_STARTUPINFO_PRESENT;
    }
    PROCESS_INFORMATION process{};
    const auto created = CreateProcessW(image.c_str(), command.data(), nullptr, nullptr, !inherit.empty(), flags,
                                        nullptr, cwd.c_str(), &startup.StartupInfo, &process);
    if (startup.lpAttributeList) DeleteProcThreadAttributeList(startup.lpAttributeList);
    if (!created) return nullptr;
    CloseHandle(process.hThread);
    return process.hProcess;
}
}
