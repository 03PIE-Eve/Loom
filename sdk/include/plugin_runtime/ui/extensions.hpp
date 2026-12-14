/** @file extensions.hpp
 * @brief Host catalog, package review and extension actions available to the desktop.
 */
#pragma once
#include <plugin_runtime/identity.hpp>
#include <plugin_runtime/task.hpp>
#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace plugin_runtime::ui {
enum class ExtensionKind { Business, Desktop, Language, Service };
enum class ExtensionAction {
    Install, Uninstall, UseDesktop, Enable, AddInstance, Configure, Disable, ShowLogs, Restart, Update,
    UninstallAndRemoveWorkspaceConfig, UninstallAndDeleteData
};
enum class ExtensionEnablement { Unspecified, Disabled, Enabled, Mixed };

struct ExtensionRelease {
    QString repository, version, name, sha256, url, moduleId;
    qint64 repositoryId = 0, bytes = 0;
    QString workbenchVersion, workbenchContract, platform;
};

struct ExtensionUpdate {
    QString version;
    qint64 received = 0, total = 0;
    bool downloading = false;
};

using ExtensionCancellation = std::function<bool()>;
using ExtensionProgress = std::function<void(qint64, qint64)>;

struct ExtensionItem {
    QString id, name, description, publisher, version, pluginId, state;
    ExtensionKind kind = ExtensionKind::Business;
    bool builtin = false, current = false, pending = false, missing = false;
    int instances = 0;
    std::vector<ExtensionAction> actions;
    QString packageHash;
    QByteArray icon;
    bool legacyReference = false;
    QString readme; // UTF-8 package README decoded by the host; description is the plain-text summary.
    QStringList categories;
    QString homepage, repository, issues, license;
    qint64 packageBytes = -1;
    QDateTime installedAt;
    QString defaultConfig;
    QStringList desktopServices;
    QString changelog;
    QString moduleId; // Preserves the identity when a conflicting user record needs a separate action key.
    ExtensionEnablement enablement = ExtensionEnablement::Unspecified;
    bool defaultOnNextLaunch = false;
    std::optional<ExtensionUpdate> update;
};

struct ExtensionPreview {
    ExtensionItem item;
    QString path, sha256;
    QString installedVersion, installedHash;
    QString sourceRepository;
    qint64 sourceRepositoryId = 0;
    std::shared_ptr<void> download;
    QString workbenchVersion, workbenchContract;
    std::vector<ExtensionPreview> companions;
    bool optional = false;
    bool selected = true;
    bool reuse = false;
};

/** Value metadata for a registered business runtime's output source. */
struct ExtensionOutputSource {
    RuntimeId runtime;
    GenerationId generation;
    std::string moduleId, moduleVersion, pluginId;
};

/** The host validates all mutations against current inventory and the reviewed archive digest. */
struct ExtensionControls {
    std::function<Result<std::vector<ExtensionItem>>()> list;
    std::function<Task<ExtensionPreview>(QString path)> preview;
    std::function<Task<void>(ExtensionAction action, QString id, QString path, QString sha256)> apply;
    /** A host that reports the installed version checks that selection again before committing. */
    std::function<Task<void>(const ExtensionPreview&)> installReviewed;
    std::function<Result<std::vector<ExtensionOutputSource>>()> outputSources;
    /** Subscribe on the workspace scheduler. The caller holds the returned token until it detaches. */
    std::function<std::shared_ptr<void>(std::function<void()>)> observe;
    std::function<Task<std::vector<ExtensionRelease>>(QString)> findGitHub;
    std::function<Task<ExtensionPreview>(ExtensionRelease, ExtensionCancellation, ExtensionProgress)> previewGitHub;
    std::function<Task<void>()> checkUpdates;
    // An empty ID selects the platform.
    std::function<std::optional<ExtensionRelease>(const QString&)> availableUpdate;
    std::function<Task<void>(ExtensionCancellation, ExtensionProgress)> preparePlatformUpdate;
    std::function<Result<void>()> installPlatformUpdate;
    std::function<QString()> platformUpdateResult;
};
} // namespace plugin_runtime::ui
