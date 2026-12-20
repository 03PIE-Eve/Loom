/** @file workspace.hpp
 * @brief 宿主独占工作区的运行定义、驱动与配置会话。仅限工作区 owner 线程。
 */
#pragma once
#include "workspace_extension_contract.hpp"
#include "suite_service.hpp"
#include "lifecycle.hpp"
#include <plugin_runtime/host/workspace_purge.hpp>
#include <plugin_runtime/loader/kernel_driver.hpp>
#include <plugin_runtime/module/origin.hpp>

namespace plugin_runtime::host { class RuntimeDiagnostics; }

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

/** @brief 装配端提供与产品绑定的操作。管理器和普通插件都不持有此表。 */
struct WorkspacePolicy {
    QString contract;
    std::function<Result<void>()> admit;
    std::function<Result<host::Execution>(const extensions::ReviewedPackage&, const host::OperationPreview&)> replace;
    std::function<Result<void>(const QString&)> releaseDesktop;
    std::function<Result<bool>(const extensions::Package&)> canDeleteLocalData;
    std::function<Result<void>(const extensions::Package&, const QStringList&)> deleteLocalData;
    std::weak_ptr<host::RuntimeDiagnostics> diagnostics{};
};

/** @brief 宿主私有实现。工作区只打开一次，管理器只获得 WorkspaceAccess 弱引用。 */
class HostWorkspace final : public WorkspaceAccess, public SuiteService, public std::enable_shared_from_this<HostWorkspace> {
public:
    using Load = std::function<Result<LoadedWorkspaceRuntime>(const extensions::Package&, extensions::ExtensionSource)>;
    using Log = std::function<void(std::string, ui::OutputLevel, ui::OutputDiagnostic)>;
    /** @brief 创建工作区，加载能力和保留身份来自宿主，管理器不参与运行登记。 */
    HostWorkspace(std::shared_ptr<IScheduler> scheduler, std::shared_ptr<Kernel> kernel,
                  std::shared_ptr<extensions::ICatalog> catalog, std::unique_ptr<WorkspacePurgeRegistry> protection,
                  Load load, Log log = {},
                  QVector<extensions::Package> bundled = {}, extensions::Language language = {}, WorkspacePolicy policy = {});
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
    /** @brief 只读来源查询随工作区失效，既不延长会话寿命也不暴露驻留表。 */
    module::OriginLookup originLookup() const;
    /** @brief 管理视图只获得拷贝，不能取得运行工厂。 */
    std::map<QString, WorkspaceResident> residents() const override;
    /** @brief 合并目录、会话及真实内核状态，查询不触发回收。 */
    Result<WorkspaceInventory> inventory() const override;
    /** @brief 未安装、无配置或无运行代均返回可区分的值快照。 */
    Result<host::PluginSnapshot> inspect(const QString& moduleId) const override;
    /** @brief 所有管理操作共用同一确认协议。 */
    Result<WorkspacePreview> preview(const WorkspaceChange& change) const override;
    /** @brief 宿主保留操作所需的审阅文件和执行器直到真实结算。 */
    Result<OperationId> submit(WorkspaceChange change, const QString& fingerprint) override;
    /** @brief 使用安装回执、服务图和已登记配置审阅组合。 */
    Result<SuiteReview> reviewSuite(const SuiteRequest& request) const override;
    /** @brief 串行执行已核验的组合计划，每次只提交一个普通生命周期操作。 */
    Task<void> applySuite(SuiteRequest request, QString fingerprint, std::shared_ptr<SuiteProgress> progress) override;
    /** @brief 仅在未关闭的宿主线程查询活动编号。 */
    std::optional<OperationId> current() const { return lifecycle_.current(); }
    /** @brief 外部操作不得插入活动事务或组合步骤之间。内部复核仍走同一工作台就绪检查。 */
    bool changing() const { return scheduler_->isCurrentThread() && (current() || !suite_.expired()); }
    /** @brief 管理器重挂后仍能查询同一回执。 */
    Result<host::OperationSnapshot> observe(OperationId id) const override { return lifecycle_.observe(id); }
    /** @brief 等待期间立即撤回，执行期由底层决定是否可撤回。 */
    Result<void> cancel(OperationId id) override { return lifecycle_.cancel(id); }
    /** @brief 关闭屏障等待相同的完成任务。 */
    Result<Task<void>> completion(OperationId id) const override { return lifecycle_.completion(id); }
    /** @brief 数据删除必须由原生插件显式承诺并有可追踪的工作区。 */
    bool canDeleteData(const extensions::Package& package) const override;
    /** @brief 原生运行定义登记一次，再启用同一映像时恢复其定义。 */
    Result<loader::PluginModule> attach(const extensions::Package& package, const std::string& alias);
    /** @brief 以当前驱动的不可变定义为准查询模块。 */
    Result<loader::PluginModule> module(const std::string& plugin) const;
    /** @brief 撤销或恢复既有登记，不移除驻留记录。 */
    Result<void> setAvailable(const std::string& plugin, loader::PluginModule module, bool enabled);
    /** @brief 清理能力随工作区租约生效，管理器重挂不改变登记。 */
    bool tracksDataRemoval() const { return session_ && scopeRecorded_ && protection_->active(); }
    /** @brief 按宿主真实目标和磁盘基线准备跨工作区清理计划。 */
    Result<std::shared_ptr<WorkspacePurgeRegistry::Purge>> planDataRemoval(const extensions::Package& package) const;
    /** @brief 返回当前工作区的协调和保存快照。 */
    Result<loader::SessionSnapshot> snapshot() const;
    /** @brief 对调用方给出的规范目标执行预览与修订校验。 */
    Result<loader::AcceptedTarget> apply(const loader::ParsedConfiguration& target);
    /** @brief 由原会话处理持久化冲突。 */
    Result<Task<loader::SaveReport>> save(std::uint64_t revision);
    /** @brief 返回宿主拥有的已登记资源，即使管理器退役也可查询。 */
    ui::Localization localization(const QString& moduleId) const;
private:
    friend class WorkspaceTransaction;
    friend class SuiteRun;
    /** @brief 单项事务在保存后核对共享包归属，向队列交接确切的已提交修订。 */
    struct SuiteGuard {
        std::function<Result<void>()> verify;
        ConfigRevision revision = 0;
    };
    std::weak_ptr<class SuiteRun> suite_;
    /** @brief 一次合并全目录或指定模块所需的内核与工作区快照。 */
    Result<WorkspaceInventory> collect(const QString& requested = {}) const;
    /** @brief 从工作区目标和已安装选择读取用于核验的快照，不混入当前操作的展示状态。 */
    Result<host::PluginSnapshot> readState(const std::string& id) const;
    /** @brief 预览和提交基于同一准入与范围判断。 */
    Result<host::OperationPreview> plan(const WorkspaceChange& change) const;
    /** @brief 只在当前编号仍有效时继续推进。 */
    void schedule(OperationId id);
    /** @brief 取得安全点后执行一次变更，重读当前选择。 */
    Result<host::Execution> start(const WorkspaceChange& change, const host::OperationPreview& plan,
                                  std::shared_ptr<SuiteGuard> guard = {});
    /** @brief 只在目标修订仍然相同时按实际配置动作关联内核实例和操作。 */
    void recordPlan(OperationId operation, ConfigRevision revision, const Result<loader::PlanReport>& result) const;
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
    WorkspacePolicy policy_;
    host::LifecycleService lifecycle_;
};
}
