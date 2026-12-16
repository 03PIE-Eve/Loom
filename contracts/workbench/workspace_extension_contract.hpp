/** @file workspace_extension_contract.hpp
 * @brief 管理器取得宿主工作区的受限操作入口。重挂管理器不转移驱动、运行定义或会话。
 */
#pragma once
#include "desktop_run_log.hpp"
#include "workbench_service_keys.hpp"
#include "message_resources.hpp"
#include <plugin_runtime/extensions/catalog.hpp>
#include <plugin_runtime/loader/session.hpp>
#include <plugin_runtime/qt/scheduler.hpp>
#include <plugin_runtime/ui/extensions.hpp>
#include <plugin_runtime/ui/localization.hpp>
#include <QVector>
#include <map>

namespace plugin_runtime::workbench {
inline constexpr char workspaceInputsKey[] = "workbench.host.extensions.inputs.v7";
inline constexpr char workspaceSessionKey[] = "workbench.host.extensions.session.v4";
inline constexpr char workspaceDataUninstallKey[] = "workbench.host.extensions.data-uninstall.v1";

/** @brief 仅宿主能通过已核验的工厂访问插件清理回调。 */
struct WorkspacePluginDataUninstall {
    std::function<Result<bool>(const extensions::Package&)> canDeleteLocalData;
    std::function<Result<void>(const extensions::Package&, const QStringList&)> deleteLocalData;
};

/** @brief 管理器可读的驻留登记快照，不包含 Runtime、工厂或加载句柄。 */
struct WorkspaceResident {
    extensions::Package package;
    ui::ExtensionOutputSource outputSource;
};

/** @brief 宿主按活动工作区确认清理范围。计划存活期间禁止其他进程加入。 */
struct WorkspacePurgePlan {
    /** @brief 释放跨进程门锁，放行后续工作区。 */
    virtual ~WorkspacePurgePlan() = default;
    QStringList configurations;
    std::string currentAlias;
    /** @brief 按保存前的版本逐项更新离线工作区。 */
    virtual Result<void> applyOffline() = 0;
    /** @brief 仅在已写入版本仍然匹配时回滚。 */
    virtual Result<void> restoreOffline() = 0;
};

/** @brief 仅工作区调度线程调用，管理器按代取得弱访问权，不能关闭宿主会话。 */
class WorkspaceAccess {
public:
    /** @brief 回收入口，不执行关闭流程。 */
    virtual ~WorkspaceAccess() = default;
    /** @brief 返回当前进程实际登记的版本，安装目录可另有候选。 */
    virtual std::map<QString, WorkspaceResident> residents() const = 0;
    /** @brief 为已审核的包提供或恢复同代定义，跨代更新须走替换协议。 */
    virtual Result<loader::PluginModule> attach(const extensions::Package& package, const std::string& alias) = 0;
    /** @brief 查询当前可用定义的真实归属。 */
    virtual Result<loader::PluginModule> module(const std::string& plugin) const = 0;
    /** @brief 切换已有定义的可用性，无法借此登记外部运行工厂。 */
    virtual Result<void> setAvailable(const std::string& plugin, loader::PluginModule module, bool enabled) = 0;
    /** @brief 当前工作区及默认工作区均已登记时，才允许展示完整清理入口。 */
    virtual bool tracksDataRemoval() const = 0;
    /** @brief 基于宿主的真实目标与磁盘基线，独占核验所有工作区。 */
    virtual Result<std::shared_ptr<WorkspacePurgePlan>> planDataRemoval(const extensions::Package& package) const = 0;
    /** @brief 读取会话目标和保存基线。 */
    virtual Result<loader::SessionSnapshot> snapshot() const = 0;
    /** @brief 宿主统一校验并接受新目标。 */
    virtual Result<loader::AcceptedTarget> apply(const loader::ParsedConfiguration& target) = 0;
    /** @brief 仅保存指定修订，出现外部冲突时交还错误。 */
    virtual Result<Task<loader::SaveReport>> save(std::uint64_t revision) = 0;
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
    std::shared_ptr<extensions::ICatalog> catalog;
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
    /** @brief 提交已审阅的单包换代，宿主在执行前再次核对指纹。 */
    std::function<Task<void>(const extensions::ReviewedPackage&, const QString&)> replaceInstalled;
    /** @brief 以候选归档摘要和当前运行范围生成确认指纹。 */
    std::function<Result<ui::ExtensionImpact>(const QString& moduleId, const QString& archiveHash)> previewInstalled;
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
