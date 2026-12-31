/** @file qt_local_data_files.hpp
 * @brief Windows 本机数据路径和清理句柄。调用方固定父目录并核对文件归属。
 */
#pragma once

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
/** @brief 以运行时错误中止当前本机文件操作。 */
[[noreturn]] inline void fail(const QString& message)
{
    throw std::runtime_error(message.toStdString());
}

/** @brief 在持有者退出时释放有效的 Windows 句柄。 */
struct CloseHandleOnExit {
    /** @brief 供 File 在重置或销毁时调用。 */
    void operator()(void* handle) const { CloseHandle(handle); }
};
using File = std::unique_ptr<void, CloseHandleOnExit>;

/** @brief 规范化本机固定盘路径，排除卷根、备用数据流和有歧义的路径分量。 */
inline QString fixedDrivePath(const QString& path)
{
    const auto clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
    static const QRegularExpression drivePath(QStringLiteral("\\A[A-Za-z]:/[^:\\x00]*\\z"));
    static const QRegularExpression ambiguous(QStringLiteral("[. ](?:/|\\z)"));
    if (clean.size() <= 3 || !drivePath.match(clean).hasMatch() || ambiguous.match(clean).hasMatch() ||
        GetDriveTypeW(QDir::toNativeSeparators(clean.left(3)).toStdWString().c_str()) != DRIVE_FIXED)
        fail(QStringLiteral("插件数据必须位于本机磁盘：%1").arg(path));
    return clean;
}

/**
 * @brief 把本机规范路径转换为 Windows 扩展路径，供文件 API 或存储引擎使用。
 * @param path 本地固定盘绝对路径，允许两种目录分隔符。调用方保留原路径作为业务标识。
 * @return 带扩展前缀的本机文件名。即使主文件名较短，其附属文件也可能超过 MAX_PATH。
 * @throws std::runtime_error 路径不符合本机规则或仍需词法规范化。
 */
inline QString nativeFilePath(const QString& path)
{
    const auto clean = fixedDrivePath(path);
    if (clean != QDir::fromNativeSeparators(path)) fail(QStringLiteral("需要规范化的本机绝对路径。"));
    return QStringLiteral("\\\\?\\") + QDir::toNativeSeparators(clean);
}

/** @brief 打开已存在的路径本身，缺失时返回空句柄，其他错误中止清理。 */
inline File openExisting(const QString& path, DWORD access, DWORD share)
{
    const auto native = nativeFilePath(path).toStdWString();
    const auto opened = CreateFileW(native.c_str(), access, share, nullptr, OPEN_EXISTING,
                                    FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (opened != INVALID_HANDLE_VALUE) return File(opened);
    const auto error = GetLastError();
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return {};
    fail(QStringLiteral("无法安全打开插件数据，请关闭正在使用该目录的 Loom 实例：%1").arg(path));
}

/** @brief 核验句柄类型并拒绝重解析点和多硬链接文件。 */
inline BY_HANDLE_FILE_INFORMATION information(const File& file, const QString& path, bool directory)
{
    BY_HANDLE_FILE_INFORMATION details{};
    if (!GetFileInformationByHandle(file.get(), &details) ||
        bool(details.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != directory ||
        (details.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || (!directory && details.nNumberOfLinks != 1))
        fail(QStringLiteral("插件数据路径包含重定向或共享文件：%1").arg(path));
    return details;
}

/** @brief 比较两次打开时的卷、文件标识、大小和写入时间。 */
inline bool sameFile(const BY_HANDLE_FILE_INFORMATION& first, const BY_HANDLE_FILE_INFORMATION& second)
{
    return first.dwVolumeSerialNumber == second.dwVolumeSerialNumber &&
        first.nFileIndexHigh == second.nFileIndexHigh && first.nFileIndexLow == second.nFileIndexLow &&
        first.nFileSizeHigh == second.nFileSizeHigh && first.nFileSizeLow == second.nFileSizeLow &&
        CompareFileTime(&first.ftLastWriteTime, &second.ftLastWriteTime) == 0;
}

/** @brief 读取时允许其他读者，准备删除时独占可写的普通文件。 */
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

/** @brief 清理期间固定各级目录，阻止核验和删除之间的目录替换。 */
class DirectoryPins {
public:
    /** @brief 固定规范目录及其祖先。缺失返回 false，重定向或句柄错误抛出异常。 */
    bool hold(const QString& absolute)
    {
        if (fixedDrivePath(absolute) != absolute) fail(QStringLiteral("需要规范化的本机绝对路径。"));
        auto path = absolute.left(3);
        for (const auto& part : absolute.mid(3).split('/', Qt::SkipEmptyParts)) {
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

/** @brief 从当前文件指针读取至多 limit 字节。 */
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

/** @brief 标记并关闭已核验的文件句柄。空句柄可重复传入。 */
inline void requestDisposition(File& file)
{
    if (!file) return;
    FILE_DISPOSITION_INFO disposition{TRUE};
    if (!SetFileInformationByHandle(file.get(), FileDispositionInfo, &disposition, sizeof(disposition)))
        fail(QStringLiteral("无法完成插件数据删除。请检查文件权限后重试。"));
    file.reset();
}
} // namespace plugin_runtime::module::local_data
