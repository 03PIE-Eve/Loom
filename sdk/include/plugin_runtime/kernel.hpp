/** @file kernel.hpp
 * @brief 提供 owner 线程的内置插件注册、实例所有权和关闭入口。
 */
#pragma once
#include <plugin_runtime/instance.hpp>
#include <plugin_runtime/lifecycle.hpp>
#include <plugin_runtime/replacement.hpp>
#include <plugin_runtime/replacement_scope.hpp>

namespace plugin_runtime {
namespace detail {
struct KernelControl;
struct CoreReplacementAccess;
struct InstanceOwnershipAccess;
}
/** @brief 本内核的并发上限。根深度为一，跨任务共享总额和同一工厂代的限额。 */
struct KernelLimits {
    std::size_t maximumInstances = 4096;
    std::size_t maximumInstancesPerRuntime = 2048;
    std::size_t maximumDepth = 128;
};

/** @brief 根视图供宿主管理。完整树按层列出在册实例，父代先于子代。 */
enum class KernelView { Roots, Tree };

/** @brief 插件名称映射只含宿主值，不包含激活回调或 Runtime 能力。 */
struct RuntimeNameSnapshot {
    RuntimeId id;
    std::string name;
};
/** @brief 指定范围的未终结实例，含清理未静止的实例。 */
struct KernelSnapshot {
    bool closing;
    bool deliveryBlocked;
    std::size_t runtimes;
    std::vector<InstanceSnapshot> instances;
    std::vector<RuntimeNameSnapshot> names;
    KernelLimits limits;
};

/** @brief 强持有已挂载实例；宿主须在 scheduler 关闭前显式 close。 */
class Kernel {
public:
    /** @brief 创建 owner 线程内核。调度器须开放，任一实例上限为零时抛出 invalid_argument。 */
    explicit Kernel(std::shared_ptr<IScheduler> scheduler, KernelLimits limits = {});
    /** @brief 禁止复制内核，避免注册表和关闭协议出现多个所有者。 */
    Kernel(const Kernel&) = delete;
    /** @brief 禁止替换存活内核的资源账目。 */
    Kernel& operator=(const Kernel&) = delete;
    /** @brief 按名称登记插件；重复名称、关闭或错误线程返回错误。 */
    Result<Runtime> registerPlugin(std::string name, Runtime::Activate activate, std::vector<ServiceRequirement> dependencies = {}, std::vector<ServiceOutput> outputs = {});
    /** @brief 登记宿主已创建的定义并保留 RuntimeId；拒绝重复名称或身份。 */
    Result<Runtime> registerRuntime(std::string name, const Runtime& runtime);
    /** @brief 获取共享索引的宿主句柄，用于隔离域配置和诊断。 */
    ServiceRegistry services() const;
    /** @brief 在 owner 线程订阅今后的变化。先订阅再读快照，按游标去重，缺口用快照恢复。 */
    Result<EffectToken> observeLifecycle(const EffectScope& owner, std::function<void(const LifecycleBatch&)> changed) const;
    /** @brief 在 owner 线程读取树和注册表的当前状态，不保留实例与服务。 */
    Result<LifecycleSnapshot> lifecycleSnapshot() const;
    /** @brief 挂载已登记工厂。任务编号在重试时复用，子实例和重挂继承。附加依赖只能收紧。 */
    Result<Instance> mount(const Runtime& runtime, std::string config = {}, RealmMap realms = {},
                           std::vector<ServiceRequirement> additionalDependencies = {}, WorkloadId workload = {});
    /** @brief 创建属于本内核索引的发布组；创建本身不激活实例。 */
    Result<PublicationGroup> holdPublication() const;
    /** @brief 以同一服务索引的组内视图挂载；正常依赖仍可用，组外不可见候选输出。 */
    Result<Instance> mountHeld(const PublicationGroup& group, const Runtime& runtime, std::string config = {},
                               RealmMap realms = {}, std::vector<ServiceRequirement> additionalDependencies = {},
                               WorkloadId workload = {});
    /** @brief 用本内核已静止根实例的最新配置及 realm 创建新 InstanceId。 */
    Result<Instance> remount(const Instance& previous);
    /** @brief 请求停止全部实例，共享关闭报告；非静止实例继续保留。 */
    Task<CleanupReport> close();
    /** @brief owner 线程读取诊断，不改变实例登记或生命周期。 */
    Result<KernelSnapshot> snapshot(KernelView view = KernelView::Roots) const;
    /** @brief 宿主按本内核未终结的根实例编号查找；已终结编号在停止回执之前移除。 */
    Result<Instance> findInstance(InstanceId id) const;
    /** @brief 只读计算替换闭包；包含全部目标 Runtime 实例、子树、实际及等待消费者。
     * 拒绝未登记 Runtime、外部消费者和开放发布组；不停止、锁定、创建或调用插件。
     */
    Result<ReplacementClosure> replacementClosure(const std::vector<RuntimeId>& runtimes) const;
    /** @brief 重新计算并原子占用真实闭包；返回唯一权限，不信任调用者编辑的旧 DTO。 */
    Result<ReplacementScope> reserveReplacement(const std::vector<RuntimeId>& runtimes);
    Result<std::vector<ReplacementScopeSnapshot>> replacements() const;
    /** @brief 观察仍属于本 Kernel 的逻辑占用解除，不表示业务替换成功。 */
    Task<void> whenReplacementReleased(OperationId operation) const;
    /** @brief 只读预检新挂载，不预留名额。执行时仍校验归属、占用、故障和预算。 */
    Result<void> checkMount(const Runtime& runtime, const RealmMap& realms = {},
                            const std::vector<ServiceRequirement>& additionalDependencies = {},
                            WorkloadId workload = {}) const;
    /** @brief 查询不可变的调度器归属，供宿主适配层拒绝跨 scheduler 绑定。 */
    bool usesScheduler(const std::shared_ptr<IScheduler>& scheduler) const;
private:
    friend struct detail::CoreReplacementAccess;
    friend struct detail::InstanceOwnershipAccess;
    std::shared_ptr<detail::KernelControl> control_;
};
} // namespace plugin_runtime
