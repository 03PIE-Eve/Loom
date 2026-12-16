/** @file uninstall_data.cpp
 * @brief 用户明确请求清理平台配置时，先固定并核验全部文件句柄，再提交删除。
 */
#include "legacy_preferences_p.hpp"
#include "uninstall_data.hpp"
#include "platform_update_win.hpp"
#include "native_file_p.hpp"
#include <plugin_runtime/loader/yaml.hpp>
#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <filesystem>
#include <memory>

namespace plugin_runtime::workbench {
namespace {
using module::detail::OpenedPath;
using module::detail::nativeModulePath;
using win_update::Handle;

/** @brief 串行化平台启动和卸载的准入检查。 */
class Admission {
public:
    /** @brief 至多等待指定毫秒数取得准入锁。 */
    explicit Admission(DWORD timeout) : mutex_(CreateMutexW(nullptr, FALSE, distribution::uninstallMutex))
    {
        if (!mutex_) return;
        const auto waited = WaitForSingleObject(mutex_.get(), timeout);
        acquired_ = waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED;
    }
    /** @brief 释放本对象实际取得的互斥锁。 */
    ~Admission() { if (acquired_) ReleaseMutex(mutex_.get()); }
    /** @brief 判断本次准入是否可以继续。 */
    explicit operator bool() const { return acquired_; }
private:
    Handle mutex_;
    bool acquired_ = false;
};

/** @brief 仅对文件或路径确定不存在的情形允许跳过。 */
bool missing(DWORD error)
{
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

/** @brief 按 Windows 路径规则比较已规范化的本机路径。 */
bool samePath(const QString& a, const QString& b)
{
    return a.compare(b, Qt::CaseInsensitive) == 0;
}

/** @brief 限定使用盘符的规范路径，排除数据流和相对路径。 */
bool localPath(const QString& path)
{
    static const QRegularExpression drive(QStringLiteral("\\A[A-Za-z]:/"));
    return drive.match(path).hasMatch() && !path.mid(2).contains(QLatin1Char(':')) &&
        !path.contains(QChar(0)) && QDir::cleanPath(path) == path;
}

/** @brief 无法访问的登记工作区留待下次重试。 */
bool reachableDrive(const QString& path)
{
    const auto drive = QDir::toNativeSeparators(path.left(3)).toStdWString();
    const auto attributes = GetFileAttributesW(drive.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

/** @brief 核实单链接常规文件的最终路径并返回大小。 */
bool verifiedFile(HANDLE file, const QString& path, std::uint64_t& size)
{
    BY_HANDLE_FILE_INFORMATION info{};
    if (GetFileType(file) != FILE_TYPE_DISK || !GetFileInformationByHandle(file, &info) ||
        info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT) || info.nNumberOfLinks != 1)
        return false;
    std::wstring native(32768, L'\0');
    const auto length = GetFinalPathNameByHandleW(file, native.data(), static_cast<DWORD>(native.size()),
                                                FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (!length || length >= native.size()) return false;
    native.resize(length);
    if (_wcsicmp(native.c_str(), nativeModulePath(path).c_str()) != 0) return false;
    size = (static_cast<std::uint64_t>(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
    return true;
}

using SettingsFiles = std::vector<std::unique_ptr<Handle>>;

/** @brief 按句柄固定删除目标，工作区配置还须通过解析。 */
bool planRemoval(const QString& path, bool workspace, SettingsFiles& files)
{
    if (!localPath(path)) return false;
    auto file = std::make_unique<Handle>(CreateFileW(nativeModulePath(path).c_str(), GENERIC_READ | DELETE,
        FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!*file) return missing(GetLastError());
    std::uint64_t size = 0;
    if (!verifiedFile(file->get(), path, size)) return false;
    if (workspace) {
        loader::YamlLimits limits;
        limits.maximumInputBytes = 8 * 1024 * 1024;
        if (size > limits.maximumInputBytes) return false;
        std::string bytes(static_cast<std::size_t>(size), '\0');
        DWORD read = 0;
        if (!ReadFile(file->get(), bytes.data(), static_cast<DWORD>(size), &read, nullptr) ||
            read != static_cast<DWORD>(size) || !loader::parseConfiguration(bytes, limits).hasValue())
            return false;
    }
    files.push_back(std::move(file));
    return true;
}

/** @brief 从有界登记表收集工作区配置文件并去重。 */
bool readWorkspaceRegistry(const QString& path, QStringList& paths)
{
    const OpenedPath input(path, false, false);
    if (!input.valid()) return missing(input.error());
    if (!samePath(path, input.finalPath()) || input.links() != 1 || input.size() > 1024 * 1024) return false;
    QByteArray bytes(static_cast<int>(input.size()), Qt::Uninitialized);
    DWORD read = 0;
    if (!input.read(bytes.data(), static_cast<DWORD>(bytes.size()), read) || read != static_cast<DWORD>(bytes.size()))
        return false;
    const auto document = QJsonDocument::fromJson(bytes);
    if (!document.isArray()) return false;
    for (const auto row : document.array()) {
        const auto target = row.toString();
        if (!localPath(target) || QFileInfo(target).fileName() != QStringLiteral("session.yaml") ||
            !reachableDrive(target)) return false;
        if (!paths.contains(target, Qt::CaseInsensitive)) paths.append(target);
    }
    return true;
}

/** @brief 仅检查直接下属的摘要目录，合并版旧配置另有嵌套文件。 */
bool planProfiles(const QDir& root, const QString& preference, SettingsFiles& files, bool legacy = false)
{
    const OpenedPath parent(root.absolutePath(), true, false);
    if (!parent.valid()) return missing(parent.error());
    if (!samePath(root.absolutePath(), parent.finalPath())) return false;
    // 持有已核实的父目录，区分空目录和枚举失败。
    const QRegularExpression digest(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    std::error_code error;
    std::filesystem::directory_iterator it(nativeModulePath(root.absolutePath()), error), end;
    for (; !error && it != end; it.increment(error)) {
        const auto name = QString::fromStdWString(it->path().filename().native());
        if (!digest.match(name).hasMatch()) continue;
        const QDir profile(root.filePath(name));
        const OpenedPath child(profile.absolutePath(), true, false);
        if (!child.valid() || !samePath(profile.absolutePath(), child.finalPath()) ||
            !planRemoval(profile.filePath(preference), false, files)) return false;
        if (legacy) {
            const QDir history(profile.filePath(QLatin1String(legacy_preferences::history)));
            const OpenedPath pin(history.absolutePath(), true, false);
            if (!pin.valid() && missing(pin.error())) continue;
            if (!pin.valid() || !samePath(history.absolutePath(), pin.finalPath()) ||
                !planRemoval(history.filePath(QLatin1String(legacy_preferences::models)), false, files)) return false;
        }
    }
    return !error;
}

/** @brief 即使旧插件已经卸载，也只清理冻结白名单内的偏好。 */
bool planLegacyPreferences(const QDir& root, SettingsFiles& files)
{
    namespace old = legacy_preferences;
    for (const auto* name : old::files)
        if (!planRemoval(root.filePath(QLatin1String(name)), false, files)) return false;
    const auto location = QLatin1String(old::location);
    return planProfiles(QDir(root.filePath(QLatin1String(old::sessionProfiles))), location, files) &&
           planProfiles(QDir(root.filePath(QLatin1String(old::combinedProfiles))), location, files, true);
}

/** @brief 锁定扩展目录并原子移除语言选择，保留其余索引内容。 */
bool clearLanguagePreference(const QDir& directory)
{
    const auto path = directory.filePath("extensions.json");
    auto catalog = std::make_unique<OpenedPath>(path, false, false);
    if (!catalog->valid()) return missing(catalog->error());
    const OpenedPath parent(directory.absolutePath(), true, false);
    if (!parent.valid() || !samePath(directory.absolutePath(), parent.finalPath())) return false;
    QLockFile lock(directory.filePath("catalog.lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0)) return false;
    if (!samePath(path, catalog->finalPath()) || catalog->links() != 1 || catalog->size() > 32u * 1024u * 1024u) return false;
    QByteArray bytes(static_cast<int>(catalog->size()), Qt::Uninitialized);
    DWORD read = 0;
    if (!catalog->read(bytes.data(), static_cast<DWORD>(bytes.size()), read) || read != static_cast<DWORD>(bytes.size()))
        return false;
    auto state = QJsonDocument::fromJson(bytes).object();
    if (state.value("formatVersion").toInt() != 1 || !state.value("extensions").isArray()) return false;
    if (!state.contains("selectedLanguage")) return true;
    state.remove("selectedLanguage");
    const auto changed = QJsonDocument(state).toJson(QJsonDocument::Compact);
    QSaveFile output(path);
    output.setDirectWriteFallback(false);
    if (!output.open(QIODevice::WriteOnly) || output.write(changed) != changed.size() || !catalog->unchanged()) return false;
    // 提交替换时继续持有目录锁和父目录句柄。
    catalog.reset();
    return output.commit();
}
}

/** @brief 在准入锁内创建进程存活标记，交由调用者持有。 */
std::shared_ptr<void> enterWorkbench()
{
    const Admission gate(1000);
    if (!gate) return {};
    const auto presence = CreateMutexW(nullptr, FALSE, distribution::runningMutex);
    if (!presence) return {};
    return std::shared_ptr<void>(presence, [](void* handle) { CloseHandle(handle); });
}

/** @brief 全部目标核验成功后才标记删除，失败时撤销此前标记。 */
bool clearPlatformSettings(const QString& profile)
{
    if (!localPath(profile)) return false;
    const OpenedPath pinned(profile, true, false);
    if (!pinned.valid()) return missing(pinned.error());
    if (!samePath(profile, pinned.finalPath())) return false;
    const QDir root(profile);
    const auto registry = root.filePath("extensions/uninstall/workspaces.json");
    QStringList workspaces{root.filePath("session.yaml"), root.filePath("platform-workspace/session.yaml")};
    if (!readWorkspaceRegistry(registry, workspaces)) return false;
    SettingsFiles files;
    for (const auto& path : workspaces)
        if (!planRemoval(path, true, files)) return false;
    for (const auto* name : {"preferences/settings.json", "preferences/extension-updates.ini",
                             "branding/brand.json", "extensions/desktop-selection.json"}) {
        if (!planRemoval(root.filePath(QLatin1String(name)), false, files)) return false;
    }
    if (!planProfiles(QDir(root.filePath("bundle-updates")), "state.json", files) ||
        !planLegacyPreferences(root, files)) return false;
    if (!planRemoval(registry, false, files)) return false;
    FILE_DISPOSITION_INFO remove{TRUE};
    const auto marked = std::find_if_not(files.begin(), files.end(), [&](const auto& file) {
        return SetFileInformationByHandle(file->get(), FileDispositionInfo, &remove, sizeof(remove)) != FALSE;
    });
    if (marked != files.end() || !clearLanguagePreference(QDir(root.filePath("extensions")))) {
        FILE_DISPOSITION_INFO keep{FALSE};
        for (auto it = files.begin(); it != marked; ++it)
            (void)SetFileInformationByHandle((*it)->get(), FileDispositionInfo, &keep, sizeof(keep));
        return false;
    }
    return true;
}

/** @brief 核实安装目录和工作台退出状态，再清理本次发行的用户偏好。 */
int uninstallLocalData(const char* version)
{
    const Admission gate(0);
    if (!gate) return 2;
    const Handle running(OpenMutexW(SYNCHRONIZE, FALSE, distribution::runningMutex));
    if (running || GetLastError() != ERROR_FILE_NOT_FOUND) return 2;
    const auto image = win_update::processImage(GetCurrentProcess());
    if (win_update::registeredDirectory(image, QString::fromLatin1(version).toStdWString()).empty()) return 2;
    const auto profile = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (!samePath(QFileInfo(profile).fileName(), QLatin1String(distribution::dataDirectory))) return 2;
    return clearPlatformSettings(profile) ? 0 : 1;
}
}
