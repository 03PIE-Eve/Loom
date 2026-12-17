/** @file instance_ownership_p.hpp
 * @brief 宿主运行拥有者的实际身份；不保存驱动、回调或第二套实例账目。
 */
#pragma once
#include <plugin_runtime/kernel.hpp>
#include <map>
#include <set>
#include <thread>
namespace plugin_runtime::detail {
/** @brief 一次预检中的同工厂用量与当前任务的故障来源。用后即弃，不预留名额。 */
struct RuntimeUsage {
    std::size_t count = 0;
    InstanceId fault;
    /** @brief 同一工厂跨任务计数，只有当前任务的故障阻止新建。 */
    void observe(const InstanceControl& state, WorkloadId workload);
    /** @brief 单次挂载和配置目标共用的边界，total 为创建前已占用的全部实例。 */
    Result<void> check(const KernelLimits& limits, std::size_t total, std::size_t depth) const;
};
/** @brief 托管身份绑定驱动的 owner 线程。 */
struct InstanceOwnerIdentity final {
    const std::thread::id thread = std::this_thread::get_id();
};
/** @brief 只接纳已冻结的真实候选子树；宿主先检查 ready，再提交 Core，随后无回调 publish。 */
class PreparedInstanceOwnership {
public:
    PreparedInstanceOwnership(const PreparedInstanceOwnership&) = delete;
    PreparedInstanceOwnership& operator=(const PreparedInstanceOwnership&) = delete;
    PreparedInstanceOwnership(PreparedInstanceOwnership&&) noexcept = default;
    PreparedInstanceOwnership& operator=(PreparedInstanceOwnership&&) = delete;
    bool ready() const noexcept;
    void publish() noexcept;

private:
    friend struct InstanceOwnershipAccess;
    struct Member {
        Instance instance;
        std::shared_ptr<const InstanceOwnerIdentity> previous;
    };
    PreparedInstanceOwnership(std::shared_ptr<const InstanceOwnerIdentity> owner, std::vector<Member> members)
        : owner_(std::move(owner)), members_(std::move(members))
    {
    }
    std::shared_ptr<const InstanceOwnerIdentity> owner_;
    std::vector<Member> members_;
    bool published_ = false;
};
/** @brief 配置驱动通过 Core 操作被托管实例，不直接读写内核表。 */
struct InstanceOwnershipAccess {
    /** @brief owner 在执行配置计划前沿在册树推演默认任务组的用量。无回调，不保留实例。 */
    class Capacity {
    public:
        /** @brief 从本内核的所有真实占用开始，含外部挂载和候选。 */
        explicit Capacity(const Kernel& kernel);
        /** @brief 父退役可能使随后处理的配置子项需要重新挂载。 */
        bool released(const Instance& instance) const;
        /** @brief 推演停止整棵子树，原地更新时保留根实例本身。 */
        void retire(const Instance& instance, bool keepRoot = false);
        /** @brief 按执行顺序计入一次挂载，失败不计费。 */
        Result<void> add(RuntimeId runtime, std::size_t depth);

    private:
        KernelLimits limits_;
        std::size_t total_ = 0;
        std::map<RuntimeId, RuntimeUsage> usage_;
        std::set<InstanceId> released_;
    };
    /** @brief 在传入的根列表后逐层追加所有在册后代。 */
    static void expand(std::vector<Instance>& roots);
    /** @brief 校验已登记定义和替换冲突。现有配置的修改、删除不占用新名额。 */
    static Result<void> checkDefinition(const Kernel&, const Runtime&, const RealmMap&,
                                        const std::vector<ServiceRequirement>&);
    /** @brief 仅在实例所属线程读取当前托管身份。 */
    static Result<std::shared_ptr<const InstanceOwnerIdentity>> owner(const Instance&);
    /** @brief 在所属线程检查实例能否推进。关闭期间仍由 stop 回执证明静止。 */
    static Result<bool> deliveryBlocked(const Instance& instance, bool closing);
    /** @brief 校验宿主的托管身份后走内核的统一根挂载路径。 */
    static Result<Instance> mount(Kernel&, std::shared_ptr<const InstanceOwnerIdentity>, const Runtime&, std::string,
                                  RealmMap, std::vector<ServiceRequirement>);
    /** @brief 由实际配置拥有者提交，recorded 指向对应驱动记录中的旧配置。 */
    static Result<OperationHandle> updateInPlace(const Instance& instance,
        const std::shared_ptr<const InstanceOwnerIdentity>& owner, std::string config, ConfigRevision expected,
        std::string& recorded);
    /** @brief 准备接纳真实子树的所有权，不能覆盖其他拥有者。发布时不分配或回调。 */
    static Result<PreparedInstanceOwnership> prepare(const Instance&, std::shared_ptr<const InstanceOwnerIdentity>);
};
} // namespace plugin_runtime::detail
