/** @file extensions.hpp
 * @brief 桌面可用的扩展目录、安装审阅结果和操作入口。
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
    UninstallAndRemoveWorkspaceConfig, UninstallAndDeleteData, Recreate, Recover
};
enum class ExtensionEnablement { Unspecified, Disabled, Enabled, Mixed };

/** @brief 由发行仓库核验的候选归档，带来源身份和工作台兼容性约束。 */
struct ExtensionRelease {
    QString repository, version, name, sha256, url, moduleId;
    qint64 repositoryId = 0, bytes = 0;
    QString workbenchVersion, workbenchContract, platform;
};

/** @brief 管理器报告的可用版本和当前传输进度。 */
struct ExtensionUpdate {
    QString version;
    qint64 received = 0, total = 0;
    bool downloading = false;
};

using ExtensionCancellation = std::function<bool()>;
using ExtensionProgress = std::function<void(qint64, qint64)>;

/** @brief 管理器按安装记录、工作区配置和实际驻留状态生成的展示项。 */
struct ExtensionItem {
    QString id, name, description, publisher, version, pluginId, state;
    ExtensionKind kind = ExtensionKind::Business;
    bool builtin = false, current = false, pending = false, missing = false;
    int instances = 0;
    std::vector<ExtensionAction> actions;
    QString packageHash;
    QByteArray icon;
    bool legacyReference = false;
    QString readme; // 由宿主解码的包内 UTF-8 说明，description 只展示纯文本摘要。
    QStringList categories;
    QString homepage, repository, issues, license;
    qint64 packageBytes = -1;
    QDateTime installedAt;
    QString defaultConfig;
    QStringList desktopServices;
    QString changelog;
    QString moduleId; // 冲突记录使用独立操作键时仍保留原始模块身份。
    ExtensionEnablement enablement = ExtensionEnablement::Unspecified;
    bool defaultOnNextLaunch = false;
    std::optional<ExtensionUpdate> update;
};

/** @brief 空闲换版的只读预览。实例名称用于展示，指纹由宿主按实际代次复核。 */
struct ExtensionImpact {
    QString fingerprint;
    QStringList instances;
    bool waitingForIdle = false;
};

/** @brief 归档与已安装状态的审阅结果，提交时原样传回受影响范围。 */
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
    /** @brief 已驻留模块换代的确认指纹，普通安装和重启生效路径留空。 */
    QString impactFingerprint = {};
    QStringList affectedInstances = {};
    bool waitingForIdle = false;
};

/** @brief 已登记的业务运行代对应的日志来源快照。 */
struct ExtensionOutputSource {
    RuntimeId runtime;
    GenerationId generation;
    std::string moduleId, moduleVersion, pluginId;
};

/** @brief 当前管理器代次的控制入口，提交变更时重新核验目录与归档摘要。 */
struct ExtensionControls {
    std::function<Result<std::vector<ExtensionItem>>()> list;
    std::function<Task<ExtensionPreview>(QString path)> preview;
    std::function<Task<void>(ExtensionAction action, QString id, QString path, QString sha256)> apply;
    /** @brief 提交前复核已安装版本和换代范围。 */
    std::function<Task<void>(const ExtensionPreview&)> installReviewed;
    std::function<Result<std::vector<ExtensionOutputSource>>()> outputSources;
    /** @brief 在工作区调度线程订阅，释放返回的令牌即取消订阅。 */
    std::function<std::shared_ptr<void>(std::function<void()>)> observe;
    std::function<Task<std::vector<ExtensionRelease>>(QString)> findGitHub;
    std::function<Task<ExtensionPreview>(ExtensionRelease, ExtensionCancellation, ExtensionProgress)> previewGitHub;
    std::function<Task<void>()> checkUpdates;
    // 空标识表示平台本身。
    std::function<std::optional<ExtensionRelease>(const QString&)> availableUpdate;
    std::function<Task<void>(ExtensionCancellation, ExtensionProgress)> preparePlatformUpdate;
    std::function<Result<void>()> installPlatformUpdate;
    std::function<QString()> platformUpdateResult;
};
} // namespace plugin_runtime::ui
