/** @file uninstall_data.cpp
 * @brief 验证平台卸载器的受限删除范围、插件数据保全和异常恢复。
 */
#include "uninstall_data.hpp"
#include <plugin_runtime/extensions/catalog.hpp>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QProcess>
#include <QTemporaryDir>
#include <qt_windows.h>
#include <array>
#include <iostream>
#include <stdexcept>

namespace {
using plugin_runtime::extensions::Catalog;
using plugin_runtime::workbench::clearPlatformSettings;
const auto workspaceYaml = "formatVersion: 1\nplugins: [{id: notes, plugin: demo, disabled: true}]\n";

/** @brief 断言清理步骤或数据保留条件成立。 */
void verify(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

/** @brief 生成隔离的测试文件和父目录。 */
void write(const QString& path, const QByteArray& bytes)
{
    verify(QDir().mkpath(QFileInfo(path).absolutePath()), "Could not create fixture directory.");
    QFile file(path);
    verify(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "Could not write fixture file.");
}

/** @brief 逐字节验证应保留的用户文件。 */
void verifyContents(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    verify(file.open(QIODevice::ReadOnly) && file.readAll() == bytes, "Cleanup removed or changed a preserved file.");
}

/** @brief 取得磁盘长路径以匹配工作台实际登记的路径。 */
QString temporaryPath(const QTemporaryDir& directory)
{
    verify(directory.isValid(), "Could not create a temporary test profile.");
    const auto native = QDir::toNativeSeparators(directory.path()).toStdWString();
    std::array<wchar_t, MAX_PATH> expanded{};
    const auto count = GetLongPathNameW(native.c_str(), expanded.data(), static_cast<DWORD>(expanded.size()));
    verify(count && count < expanded.size(), "Could not obtain the temporary test profile's long path.");
    return QDir::fromNativeSeparators(QString::fromWCharArray(expanded.data(), static_cast<int>(count)));
}

/** @brief 仅在临时目录内模拟工作台配置。 */
struct Fixture {
    QTemporaryDir temporary;
    QDir root{temporaryPath(temporary)};
    QString profile = root.filePath("Loom configuration");
    QString registry = path("extensions/uninstall/workspaces.json");
    QString builtin = path("platform-workspace/session.yaml");

    /** @brief 构造测试配置目录中的目标路径。 */
    QString path(const QString& name) const { return QDir(profile).filePath(name); }

    /** @brief 登记测试工作区的配置清单。 */
    void registerPaths(const QJsonArray& paths)
    {
        write(registry, QJsonDocument(paths).toJson(QJsonDocument::Compact));
    }
};

/** @brief 仅清理平台和登记的工作区配置，插件偏好与其他文件逐字节保留。 */
void removesOnlyOwnedConfiguration()
{
    Fixture fixture;
    const auto moduleWorkspace = fixture.path("session.yaml");
    const auto registered = fixture.root.filePath("registered project/session.yaml");
    const auto neverRegistered = fixture.root.filePath("unregistered project/session.yaml");
    const auto hashed = QString(64, QLatin1Char('a'));
    const auto bundle = QStringLiteral("bundle-updates/") + hashed;
    const auto ai = QStringLiteral("loom-ai/") + hashed;
    const auto session = QStringLiteral("loom-ai-session/") + hashed;
    const QStringList settings{
        "preferences/settings.json", "preferences/extension-updates.ini", "branding/brand.json",
        "extensions/desktop-selection.json", bundle + "/state.json"
    };
    for (const auto& path : {moduleWorkspace, fixture.builtin, registered, neverRegistered}) write(path, workspaceYaml);
    for (const auto& path : settings) write(fixture.path(path), "fixture setting");
    fixture.registerPaths({registered, fixture.builtin, registered, fixture.root.filePath("missing/session.yaml")});
    const QStringList preserved{
        fixture.path("platform-workspace/session.yaml.bak"),
        fixture.path("loom-ai-model.json"),
        fixture.path("loom-ai-ui.json"),
        fixture.path("loom-ai-session.json"),
        fixture.path(ai + "/history-location.ini"),
        fixture.path(ai + "/history/models.ini"),
        fixture.path("loom-ai-model.json.bak"),
        fixture.path("loom-ai-new.json"),
        fixture.path("another-plugin/" + hashed + "/history-location.ini"),
        fixture.path("plugins/example/settings.json"),
        fixture.path(ai + "/history/history.sqlite3"),
        fixture.path(ai + "/history/history.sqlite3-wal"),
        fixture.path(ai + "/history/report-export.md"),
        fixture.path("loom-ai/history-locations.json"),
        fixture.path("loom-ai/unrelated/history/models.ini"),
        fixture.path(session + "/history/history.sqlite3"),
        fixture.path(session + "/history/history.sqlite3-wal"),
        fixture.path(session + "/history/report-export.md"),
        fixture.path(session + "/history/models.ini"),
        fixture.path("loom-ai-session/history-locations.json"),
        fixture.path("loom-ai-session/unrelated/history-location.ini"),
        fixture.path("bundle-updates/unrelated/state.json"),
        fixture.path("extensions/package.blob"),
        fixture.root.filePath("registered project/source.md"),
        fixture.root.filePath("external plugin models/models.ini")
    };
    for (const auto& path : preserved) write(path, "preserved fixture bytes");
    const auto external = fixture.root.filePath("external plugin models");
    const auto location = fixture.path(session + "/history-location.ini");
    const auto preference = "[General]\ndirectory=" + external.toUtf8() + "\n";
    write(location, preference);

    verify(clearPlatformSettings(fixture.profile), "Removing this profile's known configuration failed.");
    for (const auto& path : {moduleWorkspace, fixture.builtin, registered, fixture.registry})
        verify(!QFile::exists(path), "Workspace configuration or registry still exists.");
    for (const auto& path : settings)
        verify(!QFile::exists(fixture.path(path)), "A known setting file still exists.");
    verifyContents(location, preference);
    for (const auto& path : preserved) verifyContents(path, "preserved fixture bytes");
    verifyContents(neverRegistered, workspaceYaml);
    verify(clearPlatformSettings(fixture.profile), "Configuration cleanup could not be repeated.");
    verifyContents(location, preference);
    for (const auto& path : preserved) verifyContents(path, "preserved fixture bytes");
    verify(clearPlatformSettings(fixture.root.filePath("profile absent")), "An absent profile should require no cleanup.");
}

/** @brief 用正式打包器和安装目录验证加装项消失、移除过的默认项能够再次安装。 */
void restoresFreshInstall(const QStringList& arguments)
{
    Fixture fixture;
    const auto root = fixture.path("extensions");
    const auto index = fixture.path("extensions/extensions.json");
    const auto metadata = fixture.root.filePath("package.json");
    const auto archive = fixture.root.filePath("language.pluginpkg");
    write(metadata, R"({
        "formatVersion":1,"kind":"language","moduleId":"org.example.locale","version":"1.0.0",
        "locale":"de","name":"Fixture","publisher":"Example",
        "translations":[{"id":"org.example.target","path":"l10n.fixture.json"}]
    })");
    write(fixture.root.filePath("l10n.fixture.json"), R"({"example":"Beispiel"})");
    verify(QProcess::execute(arguments.at(1), {
        "-DPACKAGE_JSON=" + metadata, "-DOUTPUT=" + archive, "-P", arguments.at(2)}) == 0, "Cannot build the test package.");
    const auto preview = Catalog::preview(archive);
    verify(preview.hasValue(), "Cannot read the test package.");
    const auto& package = preview.value();
    Catalog catalog(root);
    verify(catalog.install(archive, package.packageHash).hasValue() &&
           catalog.selectLanguage(package.moduleId, package.packageHash, true).hasValue(), "Cannot install and select a language.");
    const auto installed = catalog.installed();
    verify(installed.hasValue() && installed.value().size() == 1, "The original installation is missing.");
    const auto resource = installed.value().front().resourcePath;
    verify(QFile::exists(resource), "Language snapshot was not installed.");
    QFile saved(index);
    verify(saved.open(QIODevice::ReadOnly), "Cannot inspect the saved installation.");
    const auto bytes = saved.readAll();
    saved.close();
    write(fixture.builtin, workspaceYaml);
    {
        QLockFile writer(fixture.path("extensions/catalog.lock"));
        verify(writer.tryLock(0) && !clearPlatformSettings(fixture.profile), "Reset ignored the active catalog writer.");
        verifyContents(index, bytes);
        verifyContents(fixture.builtin, workspaceYaml);
    }
    verify(clearPlatformSettings(fixture.profile), "Could not remove the platform installation.");
    Catalog reinstalled(root);
    const auto empty = reinstalled.installed();
    const auto language = reinstalled.selectedLanguage();
    verify(empty.hasValue() && empty.value().isEmpty(), "A new install restored an added package.");
    verify(language.hasValue() && language.value().locale == "en" && language.value().moduleId.isEmpty(),
           "A new install did not restore the built-in language.");
    verify(!QFile::exists(resource), "An unreferenced language resource was not collected.");
    const auto seed = [&] {
        verify(reinstalled.installDefault(archive, package.packageHash).hasValue(), "Default install failed.");
        const auto rows = reinstalled.installed();
        verify(rows.hasValue(), "Cannot read defaults.");
        return rows.value().size();
    };
    verify(seed() == 1, "Old release history prevented a fresh default installation.");
    verify(reinstalled.removeInstallation(package.moduleId, package.packageHash, {}).hasValue() && seed() == 0,
           "Keeping configuration should remember removal of a default package.");
    verify(clearPlatformSettings(fixture.profile) && clearPlatformSettings(fixture.profile) && seed() == 1,
           "Repeated reset did not restore the default package.");
}

/** @brief 真实原生包的安装记录立即消失，制品被占用时不影响重装或后续回收。 */
void retiresNativePackage(const QStringList& arguments)
{
    Fixture fixture;
    const auto metadata = fixture.root.filePath("package.json");
    const auto archive = fixture.root.filePath("native.pluginpkg");
    write(metadata, R"({"formatVersion":2,"kind":"business","name":"Package fixture","publisher":"Example"})");
    verify(QProcess::execute(arguments.at(1), {
        "-DLIBRARY=" + arguments.at(3), "-DPACKAGE_JSON=" + metadata, "-DOUTPUT=" + archive,
        "-DWORKBENCH_VERSION=" + arguments.at(4), "-DWORKBENCH_CONTRACT=" + arguments.at(5),
        "-P", arguments.at(2)}) == 0, "Cannot build the native fixture.");
    const auto package = Catalog::preview(archive);
    verify(package.hasValue(), "Cannot read the native fixture.");
    const auto root = fixture.path("extensions");
    Catalog original(root);
    const auto installed = original.install(archive, package.value().packageHash);
    verify(installed.hasValue(), "Cannot install the native fixture.");
    const auto manifest = installed.value().manifestPath;
    const auto pinned = CreateFileW(manifest.toStdWString().c_str(), GENERIC_READ, FILE_SHARE_READ,
                                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    verify(pinned != INVALID_HANDLE_VALUE, "Cannot hold the installed fixture.");
    const auto cleared = clearPlatformSettings(fixture.profile);
    CloseHandle(pinned);
    Catalog reinstalled(root);
    const auto empty = reinstalled.installed();
    const auto origins = reinstalled.origins();
    verify(cleared && empty.hasValue() && empty.value().isEmpty() && origins.hasValue() && origins.value().records.isEmpty(),
           "An in-use native package or its ownership survived the reset.");
    verify(QFile::exists(manifest), "The reset forced deletion of an open artifact.");
    verify(reinstalled.collectRetired().hasValue() && !QFile::exists(manifest), "Release did not permit deferred cleanup.");
    verify(reinstalled.install(archive, package.value().packageHash).hasValue() && QFile::exists(manifest),
           "Reinstalling the native package failed.");
    verify(clearPlatformSettings(fixture.profile) && !QFile::exists(manifest), "An unused native package was not collected.");
}

/** @brief 未决事务和无法核验的目录保留原文及重试所需工作区。 */
void refusesUnsafeCatalog()
{
    Fixture fixture;
    const auto index = fixture.path("extensions/extensions.json");
    const auto journal = fixture.path("extensions/catalog.pending.json");
    write(fixture.builtin, workspaceYaml);
    write(journal, "pending");
    verify(!clearPlatformSettings(fixture.profile), "Reset discarded a pending installation without an index.");
    verifyContents(journal, "pending");
    verifyContents(fixture.builtin, workspaceYaml);
    verify(QFile::remove(journal), "Cannot finish the pending fixture.");
    write(index, "unknown");
    verify(!clearPlatformSettings(fixture.profile), "Reset replaced an invalid catalog.");
    verifyContents(index, "unknown");
    verifyContents(fixture.builtin, workspaceYaml);
    const auto valid = R"({"formatVersion":1,"extensions":[],"releases":{}})";
    write(index, valid);
    const auto alias = fixture.root.filePath("index-copy");
    verify(CreateHardLinkW(alias.toStdWString().c_str(), index.toStdWString().c_str(), nullptr) != FALSE,
           "Cannot prepare a linked catalog.");
    verify(!clearPlatformSettings(fixture.profile), "Reset accepted a linked catalog.");
    verifyContents(alias, valid);
    verifyContents(fixture.builtin, workspaceYaml);
    verify(QFile::remove(alias) && clearPlatformSettings(fixture.profile), "Retry after removing the obstruction failed.");
}

/** @brief 只有平台更新目录的异常阻塞清理，插件路径不参与枚举和校验。 */
void checksDirectoryOwnership()
{
    const auto digest = QString(64, QLatin1Char('e'));
    const QStringList roots{"bundle-updates", "loom-ai-session", "loom-ai"};
    const QStringList cases{roots[0], roots[1], roots[2], roots[0] + "/" + digest,
                            roots[1] + "/" + digest, roots[2] + "/" + digest, roots[2] + "/" + digest + "/history"};
    for (const auto& relative : cases) {
        Fixture fixture;
        const auto path = fixture.path(relative);
        const auto earlier = fixture.path("preferences/settings.json");
        const auto catalog = fixture.path("extensions/extensions.json");
        const auto preference = R"({"formatVersion":1,"extensions":[],"releases":{},"selectedLanguage":"org.loom.language.zh-cn"})";
        write(fixture.builtin, workspaceYaml);
        write(earlier, "preserve");
        write(catalog, preference);
        fixture.registerPaths({});
        const bool owned = relative.startsWith(roots.front());
        auto verifyScope = [&](bool cleared) {
            verify(cleared != owned, "An obstruction affected the wrong cleanup scope.");
            if (cleared) {
                verify(!QFile::exists(fixture.builtin) && !QFile::exists(earlier) && !QFile::exists(fixture.registry),
                       "An unrelated plugin directory prevented cleanup.");
                return;
            }
            verifyContents(fixture.builtin, workspaceYaml);
            verifyContents(earlier, "preserve");
            verifyContents(catalog, preference);
            verifyContents(fixture.registry, "[]");
        };

        write(path, "not a directory");
        verifyScope(clearPlatformSettings(fixture.profile));
        verifyContents(path, "not a directory");
        verify(QFile::remove(path), "Could not release fixture file.");

        const auto target = fixture.root.filePath("empty target");
        const auto alias = QDir::toNativeSeparators(path);
        verify(QDir().mkpath(target) &&
               QProcess::execute("cmd.exe", {"/c", "mklink", "/J", alias, QDir::toNativeSeparators(target)}) == 0,
               "Could not create an isolated empty junction.");
        const bool accepted = clearPlatformSettings(fixture.profile);
        verify(RemoveDirectoryW(alias.toStdWString().c_str()), "Could not release the isolated junction.");
        verifyScope(accepted);
        verify(QDir().mkpath(path), "Could not create empty profile directory.");
        QString setting;
        if (roots.contains(relative)) {
            setting = QDir(path).filePath(digest + (relative == "bundle-updates" ? "/state.json" : "/history-location.ini"));
            write(setting, "nested preference");
            const auto native = alias.toStdWString();
            const auto lock = CreateFileW(native.c_str(), FILE_LIST_DIRECTORY, 0, nullptr, OPEN_EXISTING,
                                          FILE_FLAG_BACKUP_SEMANTICS, nullptr);
            verify(lock != INVALID_HANDLE_VALUE, "Could not exclusively open the test directory.");
            const bool acceptedBusy = clearPlatformSettings(fixture.profile);
            CloseHandle(lock);
            verifyScope(acceptedBusy);
            verifyContents(setting, "nested preference");
        }
        verify(clearPlatformSettings(fixture.profile) && !QFile::exists(earlier) && !QFile::exists(fixture.builtin) &&
               !QFile::exists(fixture.registry),
               "Could not retry after resolving the profile obstruction.");
        if (!setting.isEmpty()) {
            if (owned)
                verify(!QFile::exists(setting), "Update state was not cleared.");
            else
                verifyContents(setting, "nested preference");
        }
    }
}

/** @brief 平台不打开插件偏好做删除预检，多链接文件和链接目标均保持原样。 */
void preservesLinkedPluginPreferences()
{
    const QStringList settings{
        "loom-ai-model.json", "loom-ai-ui.json", "loom-ai-session.json",
        QStringLiteral("loom-ai-session/") + QString(64, QLatin1Char('b')) + "/history-location.ini"
    };
    for (const auto& name : settings) {
        Fixture fixture;
        const auto path = fixture.path(name);
        const auto document = fixture.root.filePath("notes.txt");
        write(fixture.builtin, workspaceYaml);
        write(path, "preserve these notes");
        verify(CreateHardLinkW(QDir::toNativeSeparators(document).toStdWString().c_str(),
                               QDir::toNativeSeparators(path).toStdWString().c_str(), nullptr),
               "Could not hard-link the isolated AI setting.");
        verify(clearPlatformSettings(fixture.profile) && !QFile::exists(fixture.builtin),
               "An unrelated plugin preference blocked platform cleanup.");
        verifyContents(document, "preserve these notes");
        verifyContents(path, "preserve these notes");
    }
}

/** @brief 拒绝硬链接、联接和无法解析的工作区。 */
void rejectsUnsafeTargetsBeforeDeleting()
{
    Fixture fixture;
    const auto target = fixture.root.filePath("registered/session.yaml");
    const auto userFile = fixture.root.filePath("personal-workspace-copy.yaml");
    write(fixture.builtin, workspaceYaml);
    write(target, workspaceYaml);
    fixture.registerPaths({target});
    const auto nativeLink = QDir::toNativeSeparators(userFile).toStdWString();
    const auto nativeTarget = QDir::toNativeSeparators(target).toStdWString();
    verify(CreateHardLinkW(nativeLink.c_str(), nativeTarget.c_str(), nullptr), "Could not create the isolated hard link.");

    verify(!clearPlatformSettings(fixture.profile), "Cleanup accepted a hard-linked workspace.");
    verifyContents(fixture.builtin, workspaceYaml);
    verifyContents(target, workspaceYaml);
    verifyContents(userFile, workspaceYaml);
    verify(QFile::exists(fixture.registry) && QFile::remove(userFile), "Cleanup failed to preserve retry state.");

    const auto viaJunction = fixture.root.filePath("junction");
    const auto nativeAlias = QDir::toNativeSeparators(viaJunction);
    const auto realDirectory = QDir::toNativeSeparators(QFileInfo(target).absolutePath());
    verify(QProcess::execute("cmd.exe", {"/c", "mklink", "/J", nativeAlias, realDirectory}) == 0,
           "Could not create the isolated junction.");
    fixture.registerPaths({QDir(viaJunction).filePath("session.yaml")});
    const bool acceptedJunction = clearPlatformSettings(fixture.profile);
    verify(RemoveDirectoryW(nativeAlias.toStdWString().c_str()), "Could not remove the isolated junction.");
    verify(!acceptedJunction, "Cleanup followed a junction outside the registered directory.");
    verifyContents(fixture.builtin, workspaceYaml);
    verifyContents(target, workspaceYaml);

    fixture.registerPaths({target});
    write(target, "formatVersion: [malformed");
    verify(!clearPlatformSettings(fixture.profile), "Cleanup accepted unrecognized workspace contents.");
    verifyContents(fixture.builtin, workspaceYaml);
    verify(QFile::exists(fixture.registry), "Cleanup removed the retry registry.");
    write(target, workspaceYaml);

    verify(clearPlatformSettings(fixture.profile), "Cleanup could not retry after the obstruction was resolved.");
    verify(!QFile::exists(fixture.builtin) && !QFile::exists(target) && !QFile::exists(fixture.registry),
           "The retry left registered configuration on disk.");
}
}

/** @brief 独立运行卸载和重试场景。 */
int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    try {
        removesOnlyOwnedConfiguration();
        verify(app.arguments().size() == 6, "Missing package fixtures.");
        restoresFreshInstall(app.arguments());
        retiresNativePackage(app.arguments());
        refusesUnsafeCatalog();
        checksDirectoryOwnership();
        preservesLinkedPluginPreferences();
        rejectsUnsafeTargetsBeforeDeleting();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
