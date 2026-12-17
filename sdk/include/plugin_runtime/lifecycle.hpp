/** @file lifecycle.hpp
 * @brief 提供内核生命周期变更及按游标对账的纯值视图。
 */
#pragma once
#include <plugin_runtime/error.hpp>
#include <plugin_runtime/state.hpp>
#include <cstddef>

namespace plugin_runtime {
/** @brief 单个内核等待分发的最大事件条数。 */
inline constexpr std::size_t lifecycleCapacity = 256;

/** @brief 已发生的变化，失败后的退役仍会独立记录。 */
enum class LifecycleKind {
    Mounted, Waiting, Activating, Activated, Failed, Retiring, CleanupFailed, Disposed,
    BindingStaged, BindingHeld, BindingPublished, BindingRetiring, BindingReleased,
    LeaseAcquired, LeaseReleased, RolledBack, ConfigApplied
};

/** @brief 单调序号仅在同一内核中比较。外部绑定允许无实例和操作号。 */
struct LifecycleEvent {
    std::uint64_t sequence = 0;
    LifecycleKind kind{};
    InstanceId instance{};
    Epoch epoch = 0;
    OperationId operation{};
    BindingId binding{};
    std::optional<ErrorCode> error{};
};

/** @brief lostThrough 是最近一次丢失的序号上界。超过本地游标时应重取快照。 */
struct LifecycleBatch {
    std::uint64_t lostThrough = 0;
    std::vector<LifecycleEvent> events;
};

/** @brief 当前实例的身份、操作、状态和资源保留事实。 */
struct LifecycleInstance {
    InstanceId instance;
    InstanceId parent;
    RuntimeId runtime;
    Epoch epoch;
    OperationId operation;
    ConfigRevision revision;
    InstanceState state;
    std::size_t committedLeases;
    bool quarantined;
    bool deliveryBlocked;
    std::optional<ErrorCode> error;
};

/** @brief 注册表中尚未释放的绑定。 */
struct LifecycleBinding {
    BindingId binding;
    InstanceId provider;
    BindingState state;
};

/** @brief owner 线程一致性读数，接续时忽略不大于 cursor 的事件。 */
struct LifecycleSnapshot {
    std::uint64_t cursor = 0;
    std::uint64_t lostThrough = 0;
    std::uint64_t observerFailures = 0;
    std::vector<LifecycleInstance> instances;
    std::vector<LifecycleBinding> bindings;
};
} // namespace plugin_runtime
