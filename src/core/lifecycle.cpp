/** @file lifecycle.cpp
 * @brief 在 owner 线程记录有界事实，合并投递并隔离观察者。
 */
#include "kernel_p.hpp"
#include "lifecycle_p.hpp"
#include "replacement_scope_p.hpp"
#include "service_p.hpp"
#include <plugin_runtime/event.hpp>
#include <algorithm>
#include <array>

namespace plugin_runtime::detail {
/** @brief 由有效订阅持有，最后一个 effect 关闭后即释放队列与总线。 */
struct LifecycleFeed {
    /** @brief 内部协议固定为 Observer，不对外开放发送能力。 */
    explicit LifecycleFeed(const std::shared_ptr<IScheduler>& owner) : bus(owner)
    {
        bus.declare(key, EventMode::Observer).value();
    }

    EventBus<LifecycleBatch> bus;
    const EventKey key{"lifecycle"};
    std::array<LifecycleEvent, lifecycleCapacity> ring{};
};

/** @brief 在订阅间保留轻量游标。丢弃回调只触碰独立原子标志。 */
struct LifecycleJournal {
    /** @brief 观察任务始终由内核原有调度器接收。 */
    explicit LifecycleJournal(std::shared_ptr<IScheduler> owner) : scheduler(std::move(owner)) {}

    /** @brief owner 确认上一次投递被丢弃，未分发的前缀由快照补齐。 */
    void reconcile() noexcept
    {
        if (discarded->exchange(false)) {
            queued = false;
            lostThrough = cursor;
            count = 0;
        }
    }

    std::shared_ptr<IScheduler> scheduler;
    std::weak_ptr<LifecycleFeed> listeners;
    std::uint64_t cursor = 0;
    std::uint64_t lostThrough = 0;
    std::uint64_t observerFailures = 0;
    std::size_t count = 0;
    std::size_t depth = 0;
    bool queued = false;
    std::shared_ptr<std::atomic_bool> discarded = std::make_shared<std::atomic_bool>(false);
};

LifecycleTurn::LifecycleTurn(std::shared_ptr<LifecycleJournal> journal) noexcept : journal_(std::move(journal))
{
    if (journal_) ++journal_->depth;
}

LifecycleTurn::~LifecycleTurn()
{
    if (journal_ && !--journal_->depth) flushLifecycle(journal_);
}

/** @brief 固定本批上界；回调重入产生的新事实只能在下一批投递。 */
static void dispatch(const std::shared_ptr<LifecycleJournal>& journal) noexcept
{
    auto& state = *journal;
    auto listeners = state.listeners.lock();
    if (!listeners || state.depth) {
        state.queued = false;
        return;
    }
    const auto end = state.cursor;
    try {
        LifecycleBatch batch{state.lostThrough, {}};
        batch.events.reserve(state.count);
        for (auto i = end - state.count; i < end; ++i)
            batch.events.push_back(listeners->ring[i % lifecycleCapacity]);
        state.count = 0;
        auto observed = listeners->bus.observe(listeners->key, batch);
        if (observed.hasValue())
            state.observerFailures += observed.value().size();
        else
            state.lostThrough = std::max(state.lostThrough, end);
    } catch (...) {
        state.lostThrough = state.cursor;
        state.count = 0;
    }
    state.queued = false;
    flushLifecycle(journal);
}

void flushLifecycle(const std::shared_ptr<LifecycleJournal>& journal) noexcept
{
    if (!journal) return;
    auto& state = *journal;
    state.reconcile();
    if (state.depth || !state.count || state.queued) return;
    try {
        auto listeners = state.listeners.lock();
        if (!listeners || !listeners->bus.snapshot().value().liveListeners) {
            state.count = 0;
            return;
        }
        state.queued = true;
        std::weak_ptr<LifecycleJournal> weak = journal;
        if (state.scheduler->post({[weak] {
                if (auto current = weak.lock()) dispatch(current);
            }, [flag = state.discarded] { flag->store(true); }}))
            return;
    } catch (...) {
        // 诊断投递失败只留下缺口，不得使业务操作失败。
    }
    state.discarded->store(true);
    state.reconcile();
}

void recordLifecycle(const std::shared_ptr<LifecycleJournal>& journal, LifecycleEvent event, bool defer) noexcept
{
    if (!journal) return;
    auto& state = *journal;
    state.reconcile();
    event.sequence = ++state.cursor;
    auto listeners = state.listeners.lock();
    if (!listeners) return;
    if (state.count == lifecycleCapacity)
        state.lostThrough = state.cursor - lifecycleCapacity;
    else
        ++state.count;
    listeners->ring[(state.cursor - 1) % lifecycleCapacity] = event;
    if (!defer) flushLifecycle(journal);
}
} // namespace plugin_runtime::detail

namespace plugin_runtime {
Result<EffectToken> Kernel::observeLifecycle(const EffectScope& owner,
                                              std::function<void(const LifecycleBatch&)> changed) const
{
    const auto& scheduler = control_->scheduler_;
    using Output = Result<EffectToken>;
    if (!scheduler->isCurrentThread())
        return Output::failure(makeError(ErrorCode::WrongThread, "lifecycle requires owner thread"));
    if (!scheduler->isOpen())
        return Output::failure(makeError(ErrorCode::SchedulerClosed, "lifecycle scheduler closed"));
    if (!changed)
        return Output::failure(makeError(ErrorCode::InvalidArgument, "missing lifecycle observer"));
    auto& journal = control_->services_->control_->lifecycle;
    if (!journal) journal = std::make_shared<detail::LifecycleJournal>(scheduler);
    auto listeners = journal->listeners.lock();
    if (!listeners) {
        // 环缓冲与弱引用控制块分配分离，故障保留的注册表也不会固定整环。
        listeners.reset(new detail::LifecycleFeed(scheduler));
        journal->listeners = listeners;
        journal->count = 0;
    }
    return listeners->bus.on(owner, listeners->key, [listeners, after = journal->cursor, changed = std::move(changed)](
                                                      const LifecycleBatch& batch) {
        const auto first = std::find_if(batch.events.begin(), batch.events.end(),
                                        [after](const auto& event) { return event.sequence > after; });
        if (first != batch.events.end()) {
            if (first == batch.events.begin()) changed(batch);
            else changed({batch.lostThrough, {first, batch.events.end()}});
        }
        using Decision = EventDecision<LifecycleBatch>;
        return Result<Decision>::success(Decision::Continue());
    });
}

Result<LifecycleSnapshot> Kernel::lifecycleSnapshot() const
{
    using Output = Result<LifecycleSnapshot>;
    if (!control_->scheduler_->isCurrentThread())
        return Output::failure(makeError(ErrorCode::WrongThread, "lifecycle snapshot requires owner thread"));
    LifecycleSnapshot result;
    const auto& registry = *control_->services_->control_;
    if (const auto& journal = registry.lifecycle) {
        journal->reconcile();
        result.cursor = journal->cursor;
        result.lostThrough = journal->lostThrough;
        result.observerFailures = journal->observerFailures;
    }
    for (const auto& member : control_->members(KernelView::Tree)) {
        const auto snapshot = member.snapshot().value();
        const auto operation = member.operation().value();
        std::optional<ErrorCode> error;
        if (snapshot.failure) error = snapshot.failure->code;
        else if (const auto target = operation.target.tryResult();
                 target && target->hasValue() && target->value().outcome == StableOutcome::PendingMissingDependency)
            error = ErrorCode::DependencyMissing;
        result.instances.push_back({snapshot.instance, snapshot.parent, snapshot.runtime, snapshot.epoch,
                                    operation.id, snapshot.revision, snapshot.state, snapshot.committedLeases,
                                    snapshot.quarantined, snapshot.deliveryBlocked, error});
    }
    for (const auto& entry : registry.bindings) {
        const auto& binding = *entry.second;
        const auto replacement = binding.publication ? binding.publication->replacement.lock() : nullptr;
        const bool held = binding.state == BindingState::Published && replacement &&
                          replacement->state != ReplacementScopeState::Released;
        result.bindings.push_back({binding.id, binding.provider, held ? BindingState::Held : binding.state});
    }
    return Output::success(std::move(result));
}
} // namespace plugin_runtime
