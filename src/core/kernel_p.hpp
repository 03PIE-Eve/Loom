/** @file kernel_p.hpp
 * @brief Kernel 的唯一执行账目；门面和异步操作共享寿命，不借用门面地址。
 */
#pragma once
#include <atomic>
#include <plugin_runtime/kernel.hpp>
#include <map>

namespace plugin_runtime::detail {
struct ReplacementSelection {
    ReplacementClosure closure;
    std::vector<ServiceKey> outputs;
    std::map<InstanceId, Instance> instances;
    std::vector<ReplacementInput> inputs;
    std::vector<InstanceId> anchors{};
};
struct OwnedInstance {
    Instance instance;
    ReplacementMember member;
    bool blocked;
};
using KernelOwnership = std::map<InstanceId, OwnedInstance>;
struct KernelControl : std::enable_shared_from_this<KernelControl> {
    explicit KernelControl(std::shared_ptr<IScheduler> scheduler);
    Result<Runtime> registerPlugin(std::string name, Runtime::Activate activate,
                                   std::vector<ServiceRequirement> dependencies, std::vector<ServiceOutput> outputs);
    Result<Runtime> registerRuntime(std::string name, const Runtime& runtime);
    Result<Instance> mount(const Runtime& runtime, std::string config, RealmMap realms,
                           std::vector<ServiceRequirement> additionalDependencies);
    Result<PublicationGroup> holdPublication() const;
    Result<Instance> mountHeld(const PublicationGroup& group, const Runtime& runtime, std::string config,
                               RealmMap realms, std::vector<ServiceRequirement> additionalDependencies,
                               std::optional<StateSnapshot> state = {}, std::shared_ptr<StateAdmission> admission = {});
    Result<Instance> mountWithRegistry(const Runtime& runtime, std::string config, RealmMap realms,
                                       std::vector<ServiceRequirement> additionalDependencies,
                                       std::shared_ptr<ServiceRegistry> services,
                                       std::shared_ptr<const InstanceOwnerIdentity> owner = {},
                                       std::optional<StateSnapshot> state = {},
                                       std::shared_ptr<StateAdmission> admission = {});
    Result<Instance> remount(const Instance& previous);
    Task<CleanupReport> close();
    Result<KernelSnapshot> snapshot() const;
    Result<Instance> findInstance(InstanceId id) const;
    Result<KernelOwnership> inspectOwnership() const;
    Result<ReplacementClosure> replacementClosure(const std::vector<RuntimeId>& requested) const;
    Result<ReplacementSelection> selectReplacement(const std::vector<RuntimeId>& requested, bool captureInputs = false,
                                                   const std::vector<InstanceId>& anchors = {}) const;
    Result<ReplacementScope> reserveReplacement(const std::vector<RuntimeId>& requested,
                                                const std::vector<InstanceId>& anchors = {});
    Result<std::vector<ReplacementScopeSnapshot>> replacements() const;
    Task<void> whenReplacementReleased(OperationId operation) const;
    Result<void> checkMount(const Runtime& runtime, const RealmMap& realms,
                            const std::vector<ServiceRequirement>& additionalDependencies) const;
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
