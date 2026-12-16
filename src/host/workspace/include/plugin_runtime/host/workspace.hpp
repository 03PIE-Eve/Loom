/** @file workspace.hpp
 * @brief 宿主独占工作区的运行定义、驱动与配置会话。仅限工作区 owner 线程。
 */
#pragma once
#include "workspace_extension_contract.hpp"
#include <plugin_runtime/host/workspace_purge.hpp>
#include <plugin_runtime/loader/kernel_driver.hpp>

namespace plugin_runtime::workbench {
/** @brief 宿主原生加载器完成登记并核验实际模块来源后的交接结果。 */
struct LoadedWorkspaceRuntime {
    Runtime runtime;
    ui::ExtensionOutputSource source;
};

/** @brief 保留实际运行工厂和资源快照，支持同代恢复以及受控换版后的同步。 */
struct HostResident {
    extensions::Package package;
    loader::ConfiguredPlugin definition;
    ui::ExtensionOutputSource outputSource;
    ui::Localization localization;
};

/** @brief 宿主私有实现。工作区只打开一次，管理器只获得 WorkspaceAccess 弱引用。 */
class HostWorkspace final : public WorkspaceAccess {
public:
    using Load = std::function<Result<LoadedWorkspaceRuntime>(const extensions::Package&, extensions::ExtensionSource)>;
    using Log = std::function<void(std::string, ui::OutputLevel, ui::OutputDiagnostic)>;
    /** @brief 创建工作区，加载能力和保留身份来自宿主，管理器不参与运行登记。 */
    HostWorkspace(std::shared_ptr<IScheduler> scheduler, std::shared_ptr<Kernel> kernel,
                  std::shared_ptr<extensions::ICatalog> catalog, std::unique_ptr<WorkspacePurgeRegistry> protection,
                  Load load, Log log = {},
                  QVector<extensions::Package> bundled = {}, extensions::Language language = {});
    /** @brief 从工作区目标选择已装包，缺失模块保留不可用定义。成功后由调用者接受初始目标。 */
    Result<void> open(const loader::ParsedConfiguration& target, const std::optional<extensions::Package>& developer,
                      std::shared_ptr<loader::IConfigurationWriter> writer, loader::ConfigurationFileSnapshot baseline,
                      loader::YamlLimits limits = {});
    /** @brief 宿主专用，提供替换操作实际持有的驱动。 */
    std::shared_ptr<loader::KernelReconcileDriver> driver() const { return driver_; }
    /** @brief 整个工作区生命周期内唯一的配置会话。 */
    std::shared_ptr<loader::ConfigurationSession> session() const { return session_; }
    /** @brief 取实际运行记录，未登记的包返回空值。 */
    std::optional<HostResident> resident(const QString& moduleId) const;
    /** @brief 仅在真实内存换代提交后发布候选，拒绝过期通知。 */
    Result<void> publishReplacement(RuntimeId expected, extensions::Package package, loader::ConfiguredPlugin next,
                                    ui::ExtensionOutputSource outputSource);
    /** @brief 管理视图只获得拷贝，不能取得运行工厂。 */
    std::map<QString, WorkspaceResident> residents() const override;
    /** @brief 原生运行定义登记一次，再启用同一映像时恢复其定义。 */
    Result<loader::PluginModule> attach(const extensions::Package& package, const std::string& alias) override;
    /** @brief 以当前驱动的不可变定义为准查询模块。 */
    Result<loader::PluginModule> module(const std::string& plugin) const override;
    /** @brief 撤销或恢复既有登记，不移除驻留记录。 */
    Result<void> setAvailable(const std::string& plugin, loader::PluginModule module, bool enabled) override;
    /** @brief 清理能力随工作区租约生效，管理器重挂不改变登记。 */
    bool tracksDataRemoval() const override { return session_ && scopeRecorded_ && protection_->active(); }
    /** @brief 按宿主真实目标和磁盘基线准备跨工作区清理计划。 */
    Result<std::shared_ptr<WorkspacePurgePlan>> planDataRemoval(const extensions::Package& package) const override;
    /** @brief 返回当前工作区的协调和保存快照。 */
    Result<loader::SessionSnapshot> snapshot() const override;
    /** @brief 对调用方给出的规范目标执行预览与修订校验。 */
    Result<loader::AcceptedTarget> apply(const loader::ParsedConfiguration& target) override;
    /** @brief 由原会话处理持久化冲突。 */
    Result<Task<loader::SaveReport>> save(std::uint64_t revision) override;
    /** @brief 返回宿主拥有的已登记资源，即使管理器退役也可查询。 */
    ui::Localization localization(const QString& moduleId) const;
private:
    /** @brief 按来源装载、构建定义、发布登记。初次装配和运行时安装共用此路径。 */
    Result<loader::ConfiguredPlugin> registerPackage(const extensions::Package& package, const std::string& alias,
                                                      extensions::ExtensionSource source);
    std::shared_ptr<IScheduler> scheduler_;
    std::shared_ptr<Kernel> kernel_;
    std::shared_ptr<extensions::ICatalog> catalog_;
    std::unique_ptr<WorkspacePurgeRegistry> protection_;
    bool scopeRecorded_ = false;
    Load load_;
    Log log_;
    QVector<extensions::Package> bundled_;
    extensions::Language language_;
    std::map<QString, HostResident> resident_;
    std::shared_ptr<loader::KernelReconcileDriver> driver_;
    std::shared_ptr<loader::ConfigurationSession> session_;
};
}
