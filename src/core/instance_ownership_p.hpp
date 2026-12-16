/** @file instance_ownership_p.hpp
 * @brief 宿主运行拥有者的实际身份；不保存驱动、回调或第二套实例账目。
 */
#pragma once
#include <plugin_runtime/instance.hpp>
#include <thread>
namespace plugin_runtime {
class Kernel;
struct KernelLimits;
}
namespace plugin_runtime::detail {
/** @brief 一次预检中的同工厂用量与当前任务的故障来源。用后即弃，不预留名额。 */
struct RuntimeUsage {
    std::size_t count = 0;
    InstanceId fault;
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
    /** @brief 校验已登记定义和替换冲突。现有配置的修改、删除不占用新名额。 */
    static Result<void> checkDefinition(const Kernel&, const Runtime&, const RealmMap&,
                                        const std::vector<ServiceRequirement>&);
    static Result<std::shared_ptr<const InstanceOwnerIdentity>> owner(const Instance&);
    /** @brief 在所属线程检查实例能否推进。关闭期间仍由 stop 回执证明静止。 */
    static Result<bool> deliveryBlocked(const Instance& instance, bool closing);
    static Result<Instance> mount(Kernel&, std::shared_ptr<const InstanceOwnerIdentity>, const Runtime&, std::string,
                                  RealmMap, std::vector<ServiceRequirement>);
    // 准备真实子树的拥有权接纳；不能覆盖另一拥有者，发布时无分配/回调。
    static Result<PreparedInstanceOwnership> prepare(const Instance&, std::shared_ptr<const InstanceOwnerIdentity>);
};
} // namespace plugin_runtime::detail
