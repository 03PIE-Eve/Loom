/** @file workspace_extension_contract.hpp
 * @brief 管理器取得宿主工作区的受限操作入口。重挂管理器不转移驱动、运行定义或会话。
 */
#pragma once
#include "desktop_run_log.hpp"
#include "lifecycle_types.hpp"
#include "workbench_service_keys.hpp"
#include "message_resources.hpp"
#include <plugin_runtime/extensions/catalog.hpp>
#include <plugin_runtime/qt/scheduler.hpp>
#include <plugin_runtime/ui/extensions.hpp>
#include <plugin_runtime/ui/localization.hpp>
#include <QVector>
#include <algorithm>
#include <map>

namespace plugin_runtime::workbench {
inline constexpr char workspaceInputsKey[] = "workbench.host.extensions.inputs.v8";
inline constexpr char workspaceSessionKey[] = "workbench.host.extensions.session.v5";
/** @brief 按不区分大小写的模块或插件身份保护预装角色。 */
inline bool installationIdentity(const QVector<extensions::Package>& packages, const QString& module, const QString& plugin = {})
{
    return std::any_of(packages.cbegin(), packages.cend(), [&](const auto& package) {
        return package.moduleId.compare(module, Qt::CaseInsensitive) == 0 ||
               (!plugin.isEmpty() && package.pluginId.compare(plugin, Qt::CaseInsensitive) == 0);
    });
}

/** @brief 工作区运行包与只在下次启动选择的语言、桌面分开处理。 */
inline bool workspacePackage(const extensions::Package& package)
{
    return package.kind == "business" || package.kind == "service" || package.kind == "desktop-layout";
}

/** @brief 同一镜像可以重新启用，资源不同的包须切换代次或重启。 */
inline bool matchesRunningPackage(const extensions::Package& current, const extensions::Package& candidate)
{
    return current.sha256 == candidate.sha256 && current.localizationHash == candidate.localizationHash;
}

/** @brief 管理器可读的驻留登记快照，不包含 Runtime、工厂或加载句柄。 */
struct WorkspaceResident {
    extensions::Package package;
    ui::ExtensionOutputSource outputSource;
};

/** @brief 卸载默认保留配置与数据。清理工作区引用和删除业务数据需要单独确认。 */
enum class Removal { Keep, References, Data };

/** @brief 已审阅的用户意图。归档仅在受理到结算期间由宿主持有，清单中的路径不进入历史。 */
struct WorkspaceChange {
    host::Action action;
    QString moduleId, installedHash;
    Removal removal = Removal::Keep;
    std::optional<extensions::Package> candidate = {};
    std::vector<extensions::ReviewedPackage> packages = {};
    std::vector<std::shared_ptr<void>> downloads = {};
};

/** @brief 宿主私有的操作预览。生效方式来自同一个计划，只有在线换代需要桌面呈现影响范围。 */
struct WorkspacePreview {
    host::ApplyMode mode;
    QString fingerprint;
    QStringList instances;
    bool waitingForIdle;
};

/** @brief 一次读取取得安装目录、配置目标与内核实际代次。 */
struct WorkspaceInventory {
    QVector<extensions::Package> installed;
    extensions::LanguageSelection language;
    std::map<QString, host::PluginSnapshot> states;
};

/** @brief 私有管理端口。仅工作区线程调用，管理器不能直接改驱动、安装索引或配置会话。 */
class WorkspaceAccess {
public:
    /** @brief 回收入口，不执行关闭流程。 */
    virtual ~WorkspaceAccess() = default;
    /** @brief 返回当前进程实际登记的版本，安装目录可另有候选。 */
    virtual std::map<QString, WorkspaceResident> residents() const = 0;
    /** @brief 一次读取所有安装项及待恢复引用。 */
    virtual Result<WorkspaceInventory> inventory() const = 0;
    /** @brief 读取单个模块的安装、启用、运行、更新和资源状态。 */
    virtual Result<host::PluginSnapshot> inspect(const QString& moduleId) const = 0;
    /** @brief 只读计算影响范围和需确认的指纹。 */
    virtual Result<WorkspacePreview> preview(const WorkspaceChange& change) const = 0;
    /** @brief 确认后复核摘要、会话修订及真实受影响代次。 */
    virtual Result<OperationId> submit(WorkspaceChange change, const QString& fingerprint) = 0;
    /** @brief 查询活动操作或有界终态记录。 */
    virtual Result<host::OperationSnapshot> observe(OperationId id) const = 0;
    /** @brief 取消请求不能代替结算。 */
    virtual Result<void> cancel(OperationId id) = 0;
    /** @brief 取得由宿主持有的完成回执。 */
    virtual Result<Task<void>> completion(OperationId id) const = 0;
    /** @brief 核验当前包能否由宿主协调删除私有数据。 */
    virtual bool canDeleteData(const extensions::Package& package) const = 0;
};

/** @brief 对齐管理器展示和宿主运行资源的语言覆盖规则。 */
inline ui::Localization packageLocalization(const extensions::Package& package, const extensions::Language& language,
                                           const extensions::ICatalog& catalog)
{
    ui::Localization result{language.locale, {}};
    const auto resources = catalog.localizations(package);
    const auto bundled = resources.hasValue() ? resources.value() : QJsonObject{};
    auto english = package.defaultMessages;
    const auto declared = bundled.value("en").toObject();
    for (auto entry = declared.constBegin(); entry != declared.constEnd(); ++entry)
        english.insert(entry.key(), entry.value());
    const auto base = [&](const QString& id, const QString& text) {
        if (!english.contains(id) && !text.isEmpty()) english.insert(id, text);
    };
    base("metadata.name", package.name);
    base("metadata.description", package.description);
    base("metadata.readme", package.readme);
    for (const auto& category : package.categories) base("metadata.category." + category, category);
    const auto own = bundled.value(result.locale).toObject();
    const auto supplied = language.messages.value(package.moduleId).toObject();
    for (auto entry = english.constBegin(); entry != english.constEnd(); ++entry) {
        const auto source = entry.value().toString();
        const auto translated = supplied.value(entry.key()).toString();
        const auto packaged = own.value(entry.key()).toString();
        if (!translated.isEmpty() && plugin_runtime::detail::matchingMessageArguments(source, translated))
            result.messages.insert(entry.key(), translated);
        else
            result.messages.insert(entry.key(), packaged.isEmpty() ? source : packaged);
    }
    return result;
}

/** @brief 已确认的宿主安装器交接参数。 */
struct PlatformUpdateSetup {
    QString installerPath;
    QString sha256;
    QString version;
};

/** @brief 受信平台发行来源和产品身份。 */
struct PlatformReleaseSource {
    extensions::UpdateSource source;
    QString productId;
};

/** @brief 预装角色的待启动候选。 */
struct BundledUpdateSetup {
    QString moduleId, packagePath, sha256, installedHash;
    extensions::UpdateSource source;
    QString workbenchVersion, workbenchContract;
};

/** @brief 宿主长期发布的管理操作和安装目录。管理器只在自身有效代内发起操作。 */
struct WorkspaceInputs {
    std::shared_ptr<const extensions::ICatalog> catalog;
    std::shared_ptr<qt::QtScheduler> scheduler;
    std::function<bool()> closing;
    std::function<QString()> selected;
    std::function<Result<QString>()> requested;
    std::function<Result<void>(QString)> select;
    std::function<Result<void>()> restart;
    std::function<Result<std::uint64_t>(std::string, ui::OutputLevel, ui::OutputDiagnostic)> writeLog;
    QVector<extensions::Package> bundled;
    QString platformVersion;
    std::optional<PlatformReleaseSource> platformReleaseSource;
    std::function<Result<void>(const PlatformUpdateSetup&)> installPlatformUpdate;
    std::function<QString()> platformUpdateResult;
    std::function<Result<void>(const BundledUpdateSetup&)> stageBundledUpdate;
    QString workbenchContract;
    QString githubOAuthClientId;
};

/** @brief 工作区管理器的临时展示与审阅服务，退出不带走宿主运行状态。 */
class WorkspaceExtensionSession {
public:
    /** @brief 清理当前管理器代次。 */
    virtual ~WorkspaceExtensionSession() = default;
    /** @brief 控制句柄由当前管理器拥有，退役后原句柄拒绝业务。 */
    virtual std::shared_ptr<ui::ExtensionControls> controls() const = 0;
    /** @brief 绑定已打开的工作区，不重新读盘或重建实例。 */
    virtual void bindWorkspace(std::weak_ptr<WorkspaceAccess> workspace) = 0;
    /** @brief 管理器有未结配置或安装操作时阻止主动卸下。 */
    virtual bool canDetach() const = 0;
    /** @brief 更新已确认桌面的展示信息。 */
    virtual void setActiveDesktop(const extensions::Package& package) = 0;
    /** @brief 更新管理界面使用的语言快照。 */
    virtual void setActiveLanguage(extensions::Language language) = 0;
};

/** @brief 管理器仅依赖固定的宿主输入。语言服务由宿主持续发布。 */
inline module::QtPlugin workspaceExtensionsContract()
{
    return {workspaceExtensionsId,
        {ServiceRequirement::of<WorkspaceInputs>({workspaceInputsKey})},
        {ServiceOutput::of<ExtensionControlsHandle>({extensionsService}),
         ServiceOutput::of<WorkspaceExtensionSession>({workspaceSessionKey})}};
}
}
