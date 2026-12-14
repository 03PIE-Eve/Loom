#pragma once

// Windows-only helpers for explicit data removal. Callers must validate their
// own storage format, hold directory pins throughout the operation and delete
// only handles whose contents they have verified. No directory traversal.
#include <QDir>
#include <QRegularExpression>
#include <climits>
#include <map>
#include <memory>
#include <stdexcept>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace plugin_runtime::module::local_data {
[[noreturn]] inline void fail(const QString& message)
{
    throw std::runtime_error(message.toStdString());
}

struct CloseHandleOnExit {
    void operator()(void* handle) const { CloseHandle(handle); }
};
using File = std::unique_ptr<void, CloseHandleOnExit>;

inline QString fixedDrivePath(const QString& path)
{
    const auto clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
    static const QRegularExpression drivePath(QStringLiteral("\\A[A-Za-z]:/[^:\\x00]*\\z"));
    if (clean.size() <= 3 || !drivePath.match(clean).hasMatch() ||
        GetDriveTypeW(QDir::toNativeSeparators(clean.left(3)).toStdWString().c_str()) != DRIVE_FIXED)
        fail(QStringLiteral("插件数据必须位于本机磁盘：%1").arg(path));
    return clean;
}

inline File openExisting(const QString& path, DWORD access, DWORD share)
{
    const auto native = QDir::toNativeSeparators(path).toStdWString();
    const auto opened = CreateFileW(native.c_str(), access, share, nullptr, OPEN_EXISTING,
                                    FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (opened != INVALID_HANDLE_VALUE) return File(opened);
    const auto error = GetLastError();
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return {};
    fail(QStringLiteral("无法安全打开插件数据，请关闭正在使用该目录的 Loom 实例：%1").arg(path));
}

inline BY_HANDLE_FILE_INFORMATION information(const File& file, const QString& path, bool directory)
{
    BY_HANDLE_FILE_INFORMATION details{};
    if (!GetFileInformationByHandle(file.get(), &details) ||
        bool(details.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != directory ||
        (details.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || (!directory && details.nNumberOfLinks != 1))
        fail(QStringLiteral("插件数据路径包含重定向或共享文件：%1").arg(path));
    return details;
}

inline bool sameFile(const BY_HANDLE_FILE_INFORMATION& first, const BY_HANDLE_FILE_INFORMATION& second)
{
    return first.dwVolumeSerialNumber == second.dwVolumeSerialNumber &&
        first.nFileIndexHigh == second.nFileIndexHigh && first.nFileIndexLow == second.nFileIndexLow &&
        first.nFileSizeHigh == second.nFileSizeHigh && first.nFileSizeLow == second.nFileSizeLow &&
        CompareFileTime(&first.ftLastWriteTime, &second.ftLastWriteTime) == 0;
}

inline File openFile(const QString& path, bool remove)
{
    auto file = openExisting(path, remove ? GENERIC_READ | DELETE : GENERIC_READ, remove ? 0 : FILE_SHARE_READ);
    if (file) {
        const auto details = information(file, path, false);
        if (remove && (details.dwFileAttributes & FILE_ATTRIBUTE_READONLY))
            fail(QStringLiteral("插件数据文件为只读：%1").arg(path));
    }
    return file;
}

// Keep directory handles open without delete sharing so ancestor directories cannot be moved
// to another location between validation and unlinking their exact child file handles.
class DirectoryPins {
public:
    bool hold(const QString& absolute)
    {
        if (fixedDrivePath(absolute) != absolute) fail(QStringLiteral("需要规范化的本机绝对路径。"));
        auto path = absolute.left(3);
        for (const auto& part : absolute.mid(3).split('/', Qt::SkipEmptyParts)) {
            if (part.endsWith('.') || part.endsWith(' ')) fail(QStringLiteral("本机路径包含歧义名称。"));
            if (!path.endsWith('/')) path += '/';
            path += part;
            if (pins_.count(path)) continue;
            auto directory = openExisting(path, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE);
            if (!directory) return false;
            information(directory, path, true);
            pins_.emplace(path, std::move(directory));
        }
        return true;
    }
private:
    std::map<QString, File> pins_;
};

inline QByteArray readBytes(const File& file, DWORD limit, const QString& path)
{
    if (limit > DWORD(INT_MAX)) fail(QStringLiteral("插件文件读取范围过大。"));
    QByteArray bytes(static_cast<int>(limit), '\0');
    DWORD size = 0;
    if (!ReadFile(file.get(), bytes.data(), limit, &size, nullptr))
        fail(QStringLiteral("无法读取插件数据：%1").arg(path));
    bytes.resize(static_cast<int>(size));
    return bytes;
}

inline void requestDisposition(File& file)
{
    if (!file) return;
    FILE_DISPOSITION_INFO disposition{TRUE};
    if (!SetFileInformationByHandle(file.get(), FileDispositionInfo, &disposition, sizeof(disposition)))
        fail(QStringLiteral("无法完成插件数据删除。请检查文件权限后重试。"));
    file.reset();
}
} // namespace plugin_runtime::module::local_data
