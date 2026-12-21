/** @file kernel_p.hpp
 * @brief Kernel 的唯一执行账目；门面和异步操作共享寿命，不借用门面地址。
 */
#pragma once
#include <atomic>
#include <plugin_runtime/kernel.hpp>
#include <map>

namespace plugin_runtime::detail {
/** @brief 仅在单一根可重建时记录其观察声明，不复制旧代工厂。 */
struct OwnedSubscription {
    RuntimeId owner;
    RealmMap realms;
    ServiceRequirement input;
    InstanceId rebound{};
};
/** @brief 只在审阅空闲换版时创建，普通替换和故障保留路径不分配连接表。 */
struct ReplacementSubscriptions {
    std::map<InstanceId, Promise<CleanupReport>> barriers;
    std::map<InstanceId, OwnedSubscription> observers;
};
struct ReplacementSelection {
    ReplacementClosure closure;
    std::vector<ServiceKey> outputs;
    std::map<InstanceId, Instance> instances;
    std::vector<ReplacementInput> inputs;
    std::vector<InstanceId> anchors{};
    std::unique_ptr<ReplacementSubscriptions> subscriptions{};
    /** @brief 只有独立订阅者会保留范围外的父节点。父树也受影响时统一重建。 */
    bool keepsParent(const ReplacementMember& member) const
    {
        return member.parent.valid() && !instances.count(member.parent);
    }
};
struct OwnedInstance {
    Instance instance;
    ReplacementMember member;
    bool blocked;
};
using KernelOwnership = std::map<InstanceId, OwnedInstance>;
/** @brief 一次同步挂载的输入，工厂只在调用期间借用。任务与宿主归属独立于配置正文。 */
struct MountInput {
    const Runtime& runtime;
    std::string config;
    RealmMap realms;
    std::vector<ServiceRequirement> requirements;
    WorkloadId workload{};
    std::shared_ptr<const InstanceOwnerIdentity> owner{};
    std::optional<StateSnapshot> state{};
    std::shared_ptr<StateAdmission> admission{};
};
/** @brief 唯一的根索引与挂载门禁，后代仍归实际父实例所有。 */
struct KernelControl : std::enable_shared_from_this<KernelControl> {
    KernelControl(std::shared_ptr<IScheduler> scheduler, KernelLimits limits);
    Result<Runtime> registerPlugin(std::string name, Runtime::Activate activate,
                                   std::vector<ServiceRequirement> dependencies, std::vector<ServiceOutput> outputs);
    Result<Runtime> registerRuntime(std::string name, const Runtime& runtime);
    Result<PublicationGroup> holdPublication() const;
    /** @brief 同一根入口选择本内核的普通或发布视图，校验成功才登记和排队。 */
    Result<Instance> mountRoot(MountInput input, const PublicationGroup* group = nullptr);
    Result<Instance> remount(const Instance& previous);
    Task<CleanupReport> close();
    Result<KernelSnapshot> snapshot(KernelView view) const;
    /** @brief owner 沿唯一强所有权收集在册实例，闭包、诊断与准入共用。 */
    std::vector<Instance> members(KernelView view) const;
    /** @brief 在申请候选占用、创建或启动实例之前核对任务和配额。 */
    Result<void> admit(RuntimeId runtime, WorkloadId workload, std::size_t depth = 1) const;
    Result<Instance> findInstance(InstanceId id) const;
    Result<KernelOwnership> inspectOwnership() const;
    /** @brief 验证动态叶节点的声明、实际租约和必需输出，拒绝任何额外捕获的服务。 */
    bool subscriptionLeaf(const Instance& instance, const KernelOwnership& owned) const;
    Result<ReplacementClosure> replacementClosure(const std::vector<RuntimeId>& requested) const;
    Result<ReplacementSelection> selectReplacement(const std::vector<RuntimeId>& requested, bool captureInputs = false,
                                                   const std::vector<InstanceId>& anchors = {},
                                                   bool rebindSubscriptions = false) const;
    Result<ReplacementScope> reserveReplacement(const std::vector<RuntimeId>& requested,
                                                const std::vector<InstanceId>& anchors = {},
                                                bool rebindSubscriptions = false);
    Result<std::vector<ReplacementScopeSnapshot>> replacements() const;
    Task<void> whenReplacementReleased(OperationId operation) const;
    /** @brief 预检与执行共用注册表视图。无任务参数时只验证定义，零值仍需核对默认组的准入。 */
    Result<void> checkMount(const ServiceRegistry& registry, const Runtime& runtime, const RealmMap& realms,
                            const std::vector<ServiceRequirement>& requirements, std::optional<WorkloadId> workload) const;
    const KernelLimits limits_;
    std::shared_ptr<IScheduler> scheduler_;
    std::shared_ptr<ServiceRegistry> services_;
    std::map<std::string, Runtime> runtimes_;
    std::map<InstanceId, Instance> instances_;
    bool closing_ = false;
    Promise<CleanupReport> closed_;
    std::shared_ptr<std::atomic_bool> blocked_ = std::make_shared<std::atomic_bool>(false);

private:
    friend struct InstanceControl;
    /** @brief 在启动之前登记一个由本 Kernel 拥有的根实例。 */
    void registerRoot(const Instance& instance);
    /** @brief 仅在根完成清理后移除活动索引，外部句柄保留该根的来源。 */
    void retireRoot(InstanceId instance);
};
} // namespace plugin_runtime::detail
