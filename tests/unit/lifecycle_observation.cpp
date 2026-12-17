/** @file lifecycle_observation.cpp
 * @brief 用真实内核验证生命周期的跨批次顺序、快照对账和观察者隔离。
 */
#include <plugin_runtime/testing/fixture.hpp>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <type_traits>

using namespace plugin_runtime;
using Kind = LifecycleKind;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(std::string(#expr) + " at " + std::to_string(__LINE__)); } while (false)

namespace {
/** @brief 回执必须已经结算且确实具有结果。 */
template<class T> T settled(const Task<T>& task)
{
    const auto result = task.tryResult();
    CHECK(result && result->hasValue());
    return result->value();
}

/** @brief 捕获值副本，所有业务断言放在隔离回调之外，避免断言异常被观察层吸收。 */
struct Trace {
    testing::Fixture app;
    EffectScope owner{app.scheduler};
    std::vector<LifecycleEvent> events;
    std::uint64_t lostThrough = 0;

    /** @brief 同一订阅可跨越初始快照和多次重同步。 */
    void listen()
    {
        app.kernel.observeLifecycle(owner, [this](const LifecycleBatch& batch) {
            lostThrough = batch.lostThrough;
            events.insert(events.end(), batch.events.begin(), batch.events.end());
        }).value();
    }

    /** @brief 核对指定快照之后的连续增量，已由快照覆盖的事件按游标去重。 */
    void checkThrough(std::uint64_t cursor, std::uint64_t end) const
    {
        CHECK(lostThrough <= cursor && cursor < end);
        const auto start = cursor;
        for (const auto& [sequence, kind, instance, epoch, operation, binding, error] : events) {
            // 锁定事件字段白名单，增加配置、错误正文或存活句柄均须重新审查。
            using Fields = decltype(std::make_tuple(sequence, kind, instance, epoch, operation, binding, error));
            static_assert(std::is_same_v<Fields, std::tuple<std::uint64_t, Kind, InstanceId, Epoch,
                                                            OperationId, BindingId, std::optional<ErrorCode>>>);
            if (sequence > start) CHECK(sequence == ++cursor);
        }
        CHECK(cursor == end);
    }

    /** @brief 读取本轮中指定变化的首次记录。 */
    const LifecycleEvent& first(Kind kind) const
    {
        const auto it = std::find_if(events.begin(), events.end(), [=](const auto& event) { return event.kind == kind; });
        CHECK(it != events.end());
        return *it;
    }

    /** @brief 先解除独立观察作用域，确认其回调已释放。 */
    void unsubscribe()
    {
        const auto closed = owner.close();
        app.drain().value();
        CHECK(settled(closed).quiescent);
    }
};

/** @brief 订阅后、初始快照前挂载；等待者在绑定就绪后取得新操作，退役时归还相同租约。 */
void subscriptionAndBinding()
{
    Trace trace;
    auto& app = trace.app;
    auto runtime = app.kernel.registerPlugin("reader", [](Context) { return completedTask(); },
                                              {ServiceRequirement::of<int>({"source"})}).value();
    trace.listen();
    auto reader = app.kernel.mount(runtime, "secret").value();
    const auto pending = reader.operation().value();
    const auto initial = app.kernel.lifecycleSnapshot().value();
    CHECK(trace.events.empty() && initial.instances.size() == 1);
    CHECK(initial.instances.front().instance == pending.instance && initial.instances.front().operation == pending.id);
    app.drain().value();
    CHECK(settled(pending.target).outcome == StableOutcome::PendingMissingDependency);
    CHECK(trace.first(Kind::Mounted).sequence <= initial.cursor);
    CHECK(trace.first(Kind::Waiting).sequence > initial.cursor);

    auto source = app.publish({"source"}, std::make_shared<int>(7)).value();
    const auto id = source.snapshot().value().id;
    app.drain().value();
    const auto active = app.kernel.lifecycleSnapshot().value();
    const auto current = reader.operation().value();
    CHECK(current.id != pending.id && settled(current.target).outcome == StableOutcome::Active);
    CHECK(active.instances.size() == 1 && active.instances.front().state == InstanceState::Active);
    CHECK(active.instances.front().committedLeases == 1 && active.instances.front().operation == current.id);
    CHECK(active.bindings.size() == 1 && active.bindings.front().binding == id);
    CHECK(active.bindings.front().state == BindingState::Published);
    const auto stopped = reader.stop();
    app.drain().value();
    CHECK(settled(stopped).quiescent);
    app.withdraw(source).value();
    app.drain().value();
    const auto final = app.kernel.lifecycleSnapshot().value();
    CHECK(final.instances.empty() && final.bindings.empty());
    trace.checkThrough(initial.cursor, final.cursor);

    std::uint64_t previous = initial.cursor;
    for (auto kind : {Kind::Waiting, Kind::BindingStaged, Kind::BindingPublished, Kind::Activating,
                      Kind::LeaseAcquired, Kind::Activated, Kind::Retiring, Kind::LeaseReleased,
                      Kind::Disposed, Kind::BindingRetiring, Kind::BindingReleased}) {
        const auto& event = trace.first(kind);
        CHECK(previous < event.sequence);
        previous = event.sequence;
        if (kind == Kind::LeaseAcquired || kind == Kind::LeaseReleased || kind == Kind::Activated) {
            CHECK(event.instance == current.instance && event.epoch == active.instances.front().epoch);
            CHECK(event.operation == current.id);
        }
        if (kind == Kind::BindingStaged || kind == Kind::BindingPublished || kind == Kind::LeaseAcquired ||
            kind == Kind::LeaseReleased || kind == Kind::BindingRetiring || kind == Kind::BindingReleased)
            CHECK(event.binding == id);
    }
    trace.unsubscribe();
    app.finish().value();
}

/** @brief 激活失败会撤回暂存输出，快照在正常清理后仍保留原错误码。 */
void activationFailure()
{
    Trace trace;
    auto& app = trace.app;
    trace.listen();
    auto runtime = app.kernel.registerPlugin("broken", [](Context ctx) {
        ctx.provide({"partial"}, std::make_shared<int>(1)).value();
        return failedTask(makeError(ErrorCode::ActivationFailed, "secret"));
    }, {}, {ServiceOutput::of<int>({"partial"})}).value();
    const auto instance = app.kernel.mount(runtime).value();
    app.drain().value();
    const auto failed = app.kernel.lifecycleSnapshot().value();
    CHECK(failed.instances.size() == 1 && failed.instances.front().state == InstanceState::Failed);
    CHECK(failed.instances.front().error == ErrorCode::ActivationFailed && failed.bindings.empty());
    const auto& event = trace.first(Kind::Failed);
    CHECK(event.error == failed.instances.front().error && event.instance == failed.instances.front().instance);
    CHECK(trace.first(Kind::Activating).sequence < event.sequence && event.sequence < trace.first(Kind::Retiring).sequence);
    CHECK(trace.first(Kind::Retiring).sequence < trace.first(Kind::BindingReleased).sequence);
    CHECK(settled(instance.operation().value().target).outcome == StableOutcome::Failed);
    const auto stopped = instance.stop();
    app.drain().value();
    CHECK(settled(stopped).quiescent);
    trace.unsubscribe();
    app.finish().value();
}

/** @brief 候选提交不应调度观察者，解除占用后才投递携带换版操作号的发布事件。 */
void replacement(bool queued)
{
    Trace trace;
    auto& app = trace.app;
    auto provider = [](int value) {
        return Runtime([value](Context ctx) {
            ctx.provide({"version"}, std::make_shared<int>(value)).value();
            return completedTask();
        }, {}, {ServiceOutput::of<int>({"version"})});
    };
    const auto old = app.kernel.registerRuntime("provider", provider(1)).value();
    app.kernel.mount(old).value();
    app.drain().value();
    auto scope = app.kernel.reserveReplacement({old.id()}).value();
    const auto operation = scope.snapshot().value().operation;
    const auto next = provider(2);
    scope.prepareDefinitions({{old.id(), next}}).value();
    const auto stopped = scope.stop();
    app.drain().value();
    CHECK(settled(stopped).quiescent);

    trace.listen();
    const auto candidate = scope.stage(next).value();
    app.drain().value();
    const auto held = trace.first(Kind::BindingHeld);
    CHECK(held.operation == operation && held.instance == candidate.snapshot().value().instance);
    const auto count = trace.events.size();
    scope.prepareCommit().value();
    std::optional<ProviderHandle> unrelated;
    if (queued) unrelated = app.kernel.services().stage({"other"}, std::make_shared<int>(7)).value();
    const auto cursor = app.kernel.lifecycleSnapshot().value().cursor;
    scope.commitPrepared().value();
    // 已排队的无关事件也不能把尚在宿主提交窗口内的换版结果带给观察者。
    CHECK(app.drain().value() == (queued ? 1U : 0U));
    CHECK(trace.events.size() == count + (queued ? 1U : 0U));
    if (queued) CHECK(trace.events.back().binding == unrelated->snapshot().value().id);
    const auto locked = app.kernel.lifecycleSnapshot().value();
    CHECK(locked.cursor == cursor && std::any_of(locked.bindings.begin(), locked.bindings.end(), [&](const auto& item) {
        return item.binding == held.binding && item.state == BindingState::Held;
    }));
    scope.release().value();
    CHECK(trace.events.back().sequence == cursor);
    app.drain().value();
    const auto& published = trace.first(Kind::BindingPublished);
    CHECK(published.sequence > cursor && published.operation == operation);
    CHECK(published.binding == held.binding && published.instance == held.instance && published.epoch == held.epoch);
    trace.unsubscribe();
    if (unrelated) app.withdraw(*unrelated).value();
    app.finish().value();
}

/** @brief 短时绑定在无监听时没有任务；积压和拒投都留下可对账的缺口。 */
void recovery()
{
    Trace trace;
    auto& app = trace.app;
    auto churn = [&] {
        const auto source = app.publish({"temporary"}, std::make_shared<int>(1)).value();
        source.retire().value();
        source.release().value();
    };
    churn();
    CHECK(app.drain().value() == 0);
    trace.listen();
    app.drain().value();
    const auto before = app.kernel.lifecycleSnapshot().value();
    for (std::size_t i = 0; i < lifecycleCapacity; ++i) churn();
    const auto live = app.publish({"live"}, std::make_shared<int>(2)).value();
    CHECK(trace.events.empty());
    app.drain().value();
    const auto recovered = app.kernel.lifecycleSnapshot().value();
    CHECK(trace.lostThrough > before.cursor && trace.lostThrough == recovered.lostThrough);
    CHECK(trace.events.size() == lifecycleCapacity && recovered.bindings.size() == 1);
    trace.checkThrough(recovered.lostThrough, recovered.cursor);
    CHECK(recovered.bindings.front().binding == live.snapshot().value().id);
    CHECK(recovered.bindings.front().state == BindingState::Published);
    trace.events.clear();
    app.withdraw(live).value();
    app.drain().value();
    const auto resumed = app.kernel.lifecycleSnapshot().value();
    trace.checkThrough(recovered.cursor, resumed.cursor);

    app.scheduler->rejectNext();
    churn();
    app.drain().value();
    const auto rejected = app.kernel.lifecycleSnapshot().value();
    CHECK(rejected.lostThrough > resumed.cursor && rejected.bindings.empty());
    trace.unsubscribe();
    churn();
    CHECK(app.drain().value() == 0);
    app.finish().value();
}

/** @brief 只旁路下一次投递，允许工作线程丢弃已接受的任务，同时保留正常清理队列。 */
struct DiscardScheduler final : IScheduler {
    testing::FakeScheduler queue, detached;
    std::atomic_bool intercept{false};

    /** @brief 两条队列都按调度器契约接收任务。 */
    bool post(ScheduledJob job) override { return (intercept.exchange(false) ? detached : queue).post(std::move(job)); }
    /** @brief 两条队列共用创建线程。 */
    bool isCurrentThread() const noexcept override { return queue.isCurrentThread(); }
    /** @brief 旁路关闭不影响后续正常分发。 */
    bool isOpen() const override { return queue.isOpen(); }
};

/** @brief 工作线程丢弃已接受的观察任务后，owner 可见丢失上界，下一批仍能正常投递。 */
void discarded()
{
    auto scheduler = std::make_shared<DiscardScheduler>();
    Kernel kernel(scheduler);
    EffectScope owner(scheduler);
    LifecycleBatch received;
    kernel.observeLifecycle(owner, [&](const LifecycleBatch& batch) { received = batch; }).value();
    scheduler->queue.runUntilIdle().value();
    scheduler->intercept.store(true);
    const auto source = kernel.services().stage({"dropped"}, std::make_shared<int>(1)).value();
    CHECK(scheduler->detached.pending() == 1);
    std::thread worker([&] { scheduler->detached.close(); });
    worker.join();
    const auto gap = kernel.lifecycleSnapshot().value();
    CHECK(gap.cursor > 0 && gap.lostThrough == gap.cursor && received.events.empty());
    source.publish().value();
    scheduler->queue.runUntilIdle().value();
    CHECK(received.lostThrough == gap.cursor && received.events.size() == 1);
    CHECK(received.events.front().sequence == gap.cursor + 1 && received.events.front().kind == Kind::BindingPublished);
    source.retire().value();
    source.release().value();
    const auto closed = owner.close();
    const auto stopped = kernel.close();
    scheduler->queue.runUntilIdle().value();
    CHECK(settled(closed).quiescent && settled(stopped).quiescent);
}

/** @brief 抛错、自退订与重入停止互不干扰，停止不改写已经提交的激活回执。 */
void isolation()
{
    Trace trace;
    auto& app = trace.app;
    std::size_t failures = 0, calls = 0;
    app.kernel.observeLifecycle(trace.owner, [&](const LifecycleBatch&) {
        ++failures;
        throw std::runtime_error("observer error");
    }).value();
    std::optional<EffectToken> once;
    once = app.kernel.observeLifecycle(trace.owner, [&](const LifecycleBatch&) {
        ++calls;
        once->close();
    }).value();
    trace.listen();
    std::optional<Instance> instance;
    std::optional<Task<CleanupReport>> stopped;
    bool committed = false;
    app.kernel.observeLifecycle(trace.owner, [&](const LifecycleBatch& batch) {
        for (const auto& event : batch.events) {
            if (event.kind != Kind::Activated) continue;
            committed = instance->snapshot().value().state == InstanceState::Active &&
                        instance->operation().value().target.isReady();
            stopped = instance->stop();
        }
    }).value();
    auto runtime = app.kernel.registerPlugin("once", [](Context) { return completedTask(); }).value();
    instance = app.kernel.mount(runtime).value();
    const auto original = instance->operation().value();
    app.drain().value();
    CHECK(committed && stopped && settled(*stopped).quiescent);
    CHECK(calls == 1 && failures > 1 && app.kernel.lifecycleSnapshot().value().observerFailures == failures);
    CHECK(trace.first(Kind::Activated).sequence < trace.first(Kind::Disposed).sequence);
    CHECK(settled(original.target).outcome == StableOutcome::Active);
    trace.unsubscribe();
    app.finish().value();
}
} // namespace

/** @brief 各场景独立关闭内核和观察作用域。 */
int main()
{
    try {
        subscriptionAndBinding();
        activationFailure();
        replacement(false);
        replacement(true);
        recovery();
        discarded();
        isolation();
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
