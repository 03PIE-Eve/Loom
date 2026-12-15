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

class Admission {
public:
    explicit Admission(DWORD timeout) : mutex_(CreateMutexW(nullptr, FALSE, distribution::uninstallMutex))
    {
        if (!mutex_) return;
        const auto waited = WaitForSingleObject(mutex_.get(), timeout);
        acquired_ = waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED;
    }
    ~Admission() { if (acquired_) ReleaseMutex(mutex_.get()); }
    explicit operator bool() const { return acquired_; }
private:
    Handle mutex_;
    bool acquired_ = false;
};

bool missing(DWORD error)
{
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

bool samePath(const QString& a, const QString& b)
{
    return a.compare(b, Qt::CaseInsensitive) == 0;
}

bool localPath(const QString& path)
{
    static const QRegularExpression drive(QStringLiteral("\\A[A-Za-z]:/"));
    return drive.match(path).hasMatch() && !path.mid(2).contains(QLatin1Char(':')) &&
        !path.contains(QChar(0)) && QDir::cleanPath(path) == path;
}

bool reachableDrive(const QString& path)
{
    const auto drive = QDir::toNativeSeparators(path.left(3)).toStdWString();
    const auto attributes = GetFileAttributesW(drive.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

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

bool planProfiles(const QDir& root, const QString& preference, SettingsFiles& files, bool legacy = false)
{
    const OpenedPath parent(root.absolutePath(), true, false);
    if (!parent.valid()) return missing(parent.error());
    if (!samePath(root.absolutePath(), parent.finalPath())) return false;
    // QDir::entryList cannot distinguish an empty directory from a failed scan.
    // Keep the verified parent pinned through enumeration and file preflight.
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
            const QDir history(profile.filePath("history"));
            const OpenedPath pin(history.absolutePath(), true, false);
            if (!pin.valid() && missing(pin.error())) continue;
            if (!pin.valid() || !samePath(history.absolutePath(), pin.finalPath()) ||
                !planRemoval(history.filePath("models.ini"), false, files)) return false;
        }
    }
    return !error;
}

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
    // The catalog lock and verified parent pin stay held through the replacement.
    catalog.reset();
    return output.commit();
}
}

std::shared_ptr<void> enterWorkbench()
{
    const Admission gate(1000);
    if (!gate) return {};
    const auto presence = CreateMutexW(nullptr, FALSE, distribution::runningMutex);
    if (!presence) return {};
    return std::shared_ptr<void>(presence, [](void* handle) { CloseHandle(handle); });
}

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
                             "branding/brand.json", "extensions/desktop-selection.json",
                             "loom-ai-model.json", "loom-ai-ui.json", "loom-ai-session.json"}) {
        if (!planRemoval(root.filePath(QLatin1String(name)), false, files)) return false;
    }
    // In-place upgrades may leave preferences from the combined AI plugin.
    if (!planProfiles(QDir(root.filePath("bundle-updates")), "state.json", files) ||
        !planProfiles(QDir(root.filePath("loom-ai-session")), "history-location.ini", files) ||
        !planProfiles(QDir(root.filePath("loom-ai")), "history-location.ini", files, true)) return false;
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
