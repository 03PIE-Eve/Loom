/** @file scoped_timer.cpp
 * @brief 验证固定延迟、代次取消、回调排空与时钟保留载荷的边界。
 */
#include "../support/notification_scheduler.hpp"
#include <plugin_runtime/scoped_timer.hpp>
#include <plugin_runtime/instance.hpp>
#include <plugin_runtime/testing/fake_clock.hpp>
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <thread>

using namespace plugin_runtime;
using namespace std::chrono_literals;
using testing::FakeClock;
using testing::FakeScheduler;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string(#x) + " at " + std::to_string(__LINE__)); } while (false)

namespace {
/** @brief 检查初次登记、零延迟、无回调、错误归属及终结后自动摘账。 */
void singleAndGuards()
{
    auto scheduler = std::make_shared<FakeScheduler>();
    auto clock = std::make_shared<FakeClock>();
    auto instance = Instance::mount(Runtime([](Context) { return completedTask(); }), scheduler);
    auto active = instance.whenActiveAfter();
    scheduler->runUntilIdle().value();
    auto owner = active.tryResult()->value();
    int calls = 0;
    auto callback = [&](CancellationToken) { ++calls; return completedTask(); };
    CHECK(!ScopedTimer::interval(owner, scheduler, clock, 0ms, callback).hasValue());
    CHECK(!ScopedTimer::interval(owner, scheduler, clock, -1ms, callback).hasValue());
    CHECK(!ScopedTimer::after(owner, scheduler, clock, -1ms, callback).hasValue());
    CHECK(!ScopedTimer::after(owner, scheduler, clock, 0ms, {}).hasValue());
    CHECK(!ScopedTimer::after(owner, std::make_shared<FakeScheduler>(), clock, 0ms, callback).hasValue());
    const auto baseline = instance.snapshot().value().resources.effects.size();
    auto once = ScopedTimer::after(owner, scheduler, clock, 0ms, callback).value();
    CHECK(clock->advance(0ms).value() == 1 && calls == 0);
    scheduler->runUntilIdle().value();
    CHECK(once.ready().tryResult()->hasValue() && once.finished().tryResult()->hasValue() && calls == 1);
    CHECK(instance.snapshot().value().resources.effects.size() == baseline);
    CHECK(once.close().tryResult()->value().quiescent);

    auto queued = ScopedTimer::after(owner, scheduler, clock, 0ms, callback).value();
    scheduler->runUntilIdle().value();
    CHECK(clock->advance(0ms).value() == 1);
    auto replacement = instance.update("next", 1).value();
    scheduler->runUntilIdle().value();
    CHECK(replacement.target.tryResult()->value().outcome == StableOutcome::Active && calls == 1);
    CHECK(queued.finished().tryResult()->error().code == ErrorCode::OperationCancelled);
    CHECK(!ScopedTimer::after(owner, scheduler, clock, 0ms, callback).hasValue());
    auto closed = instance.stop();
    scheduler->runUntilIdle().value();
    CHECK(closed.tryResult()->value().quiescent);
}

/** @brief 长任务不补发，停止等待最后一轮真实完成，时钟残留不再持有业务捕获。 */
void fixedDelay()
{
    auto scheduler = std::make_shared<FakeScheduler>();
    auto clock = std::make_shared<FakeClock>();
    auto instance = Instance::mount(Runtime([](Context) { return completedTask(); }), scheduler);
    auto active = instance.whenActiveAfter();
    scheduler->runUntilIdle().value();
    auto owner = active.tryResult()->value();
    Promise<void> first, second;
    CancellationToken cancellation;
    int calls = 0;
    auto payload = std::make_shared<int>(0);
    std::weak_ptr<int> weak = payload;
    auto repeated = ScopedTimer::interval(owner, scheduler, clock, 5ms, [&, payload](CancellationToken token) {
        cancellation = token;
        return ++calls == 1 ? first.task() : second.task();
    }).value();
    payload.reset();
    scheduler->runUntilIdle().value();
    CHECK(clock->advance(5ms).value() == 1);
    scheduler->runUntilIdle().value();
    CHECK(calls == 1 && clock->advance(50ms).value() == 0);
    std::thread completion([first] { first.resolve(); });
    completion.join();
    CHECK(clock->advance(50ms).value() == 0);
    scheduler->runUntilIdle().value();
    CHECK(clock->advance(4ms).value() == 0 && calls == 1);
    CHECK(clock->advance(1ms).value() == 1);
    scheduler->runUntilIdle().value();
    CHECK(calls == 2);

    auto delayed = std::make_shared<int>(0);
    std::weak_ptr<int> delayedWeak = delayed;
    ScopedTimer::after(owner, scheduler, clock, 1h, [&, delayed](CancellationToken) {
        ++calls;
        return completedTask();
    }).value();
    delayed.reset();
    scheduler->runUntilIdle().value();
    auto stopped = instance.stop();
    scheduler->runUntilIdle().value();
    CHECK(cancellation.isCancellationRequested() && !stopped.isReady() && !weak.expired());
    CHECK(delayedWeak.expired() && !repeated.finished().isReady());
    second.resolve();
    scheduler->runUntilIdle().value();
    CHECK(stopped.tryResult()->value().quiescent && weak.expired());
    CHECK(repeated.finished().tryResult()->error().code == ErrorCode::OperationCancelled);
    CHECK(clock->advance(50ms).value() == 0 && clock->advance(1h).value() == 0);
    scheduler->runUntilIdle().value();
    CHECK(calls == 2);
}

/** @brief 错误终止周期，不把业务失败或时钟丢弃记成清理未静止。 */
void failures()
{
    auto scheduler = std::make_shared<FakeScheduler>();
    auto clock = std::make_shared<FakeClock>();
    auto instance = Instance::mount(Runtime([](Context) { return completedTask(); }), scheduler);
    auto active = instance.whenActiveAfter();
    scheduler->runUntilIdle().value();
    auto owner = active.tryResult()->value();
    const auto baseline = instance.snapshot().value().resources.effects.size();
    auto throwing = ScopedTimer::interval(owner, scheduler, clock, 1ms, [](CancellationToken) -> Task<void> {
        throw std::runtime_error("test");
    }).value();
    auto failed = ScopedTimer::interval(owner, scheduler, clock, 1ms, [](CancellationToken) {
        return failedTask(makeError(ErrorCode::ConfigInvalid, "test"));
    }).value();
    std::optional<ScopedTimer> cycle;
    cycle.emplace(ScopedTimer::after(owner, scheduler, clock, 1ms, [&](CancellationToken) {
        return cycle->finished();
    }).value());
    CHECK(clock->advance(1ms).value() == 3);
    scheduler->runUntilIdle().value();
    CHECK(throwing.finished().tryResult()->error().code == ErrorCode::CallbackFailed);
    CHECK(failed.finished().tryResult()->error().code == ErrorCode::ConfigInvalid);
    CHECK(cycle->finished().tryResult()->error().code == ErrorCode::CleanupCycle);
    CHECK(clock->pending() == 0 && instance.snapshot().value().resources.effects.size() == baseline);

    auto unused = [](CancellationToken) { return completedTask(); };
    auto discarded = ScopedTimer::after(owner, scheduler, clock, 1ms, unused).value();
    clock->close().value();
    auto rejected = ScopedTimer::after(owner, scheduler, clock, 1ms, unused).value();
    scheduler->runUntilIdle().value();
    CHECK(discarded.ready().tryResult()->hasValue() && discarded.finished().tryResult()->error().code == ErrorCode::ClockClosed);
    CHECK(rejected.ready().tryResult()->error().code == ErrorCode::ClockClosed);
    CHECK(rejected.finished().tryResult()->error().code == ErrorCode::ClockClosed);
    auto closed = instance.stop();
    scheduler->runUntilIdle().value();
    CHECK(closed.tryResult()->value().quiescent);
}

/** @brief 其他计时器的清理期间跳过该周期，门禁解除后按原周期继续。 */
void siblingCleanup()
{
    auto scheduler = std::make_shared<FakeScheduler>();
    auto clock = std::make_shared<FakeClock>();
    auto instance = Instance::mount(Runtime([](Context) { return completedTask(); }), scheduler);
    scheduler->runUntilIdle().value();
    auto owner = instance.whenActiveAfter().tryResult()->value();
    Promise<void> gate;
    auto first = ScopedTimer::after(owner, scheduler, clock, 1ms, [&](CancellationToken) {
        return gate.task();
    }).value();
    int calls = 0;
    auto sibling = ScopedTimer::interval(owner, scheduler, clock, 2ms, [&](CancellationToken) {
        ++calls;
        return completedTask();
    }).value();
    clock->advance(1ms).value();
    scheduler->runUntilIdle().value();
    auto closing = first.close();
    scheduler->runUntilIdle().value();
    CHECK(!closing.isReady() && owner.identity().error().code == ErrorCode::ContextClosing);
    CHECK(clock->advance(1ms).value() == 1);
    scheduler->runUntilIdle().value();
    CHECK(!sibling.finished().isReady() && calls == 0);
    gate.resolve();
    scheduler->runUntilIdle().value();
    CHECK(closing.tryResult()->value().quiescent && clock->advance(1ms).value() == 0);
    CHECK(clock->advance(1ms).value() == 1);
    scheduler->runUntilIdle().value();
    CHECK(calls == 1 && !sibling.finished().isReady());
    auto stopped = instance.stop();
    scheduler->runUntilIdle().value();
    CHECK(stopped.tryResult()->value().quiescent);
}

/** @brief 拒绝唤醒时不进入插件，业务回调重入 stop 后仍须等本轮工作排空。 */
void rejectedAndReentrant()
{
    auto scheduler = std::make_shared<test::NotificationScheduler>();
    auto clock = std::make_shared<FakeClock>();
    auto instance = Instance::mount(Runtime([](Context) { return completedTask(); }), scheduler);
    auto active = instance.whenActiveAfter();
    scheduler->queue.runUntilIdle().value();
    auto owner = active.tryResult()->value();
    int calls = 0;
    const auto baseline = instance.snapshot().value().resources.effects.size();
    auto payload = std::make_shared<int>();
    std::weak_ptr<int> weak = payload;
    auto rejected = ScopedTimer::after(owner, scheduler, clock, 0ms, [&, payload](CancellationToken) {
        ++calls;
        return completedTask();
    }).value();
    scheduler->queue.runUntilIdle().value();
    payload.reset();
    int attempts = 0;
    scheduler->onPost = [&] { scheduler->reject = ++attempts == 1; };
    CHECK(clock->advance(0ms).value() == 1);
    scheduler->onPost = {};
    scheduler->reject = false;
    scheduler->queue.runUntilIdle().value();
    CHECK(weak.expired() && instance.snapshot().value().resources.effects.size() == baseline);
    CHECK(calls == 0 && rejected.finished().tryResult()->error().code == ErrorCode::SchedulerClosed);
    auto persistent = ScopedTimer::after(owner, scheduler, clock, 0ms, [&](CancellationToken) {
        ++calls;
        return completedTask();
    }).value();
    scheduler->queue.runUntilIdle().value();
    scheduler->reject = true;
    CHECK(clock->advance(0ms).value() == 1);
    scheduler->reject = false;
    CHECK(calls == 0 && persistent.finished().tryResult()->error().code == ErrorCode::SchedulerClosed);
    auto released = persistent.close();
    scheduler->queue.runUntilIdle().value();
    CHECK(released.tryResult()->value().quiescent);

    Promise<void> gate;
    std::optional<Task<CleanupReport>> stopped;
    auto timer = ScopedTimer::after(owner, scheduler, clock, 0ms, [&](CancellationToken token) {
        ++calls;
        stopped.emplace(instance.stop());
        CHECK(token.isCancellationRequested());
        return gate.task();
    }).value();
    CHECK(clock->advance(0ms).value() == 1);
    scheduler->queue.runUntilIdle().value();
    CHECK(stopped && !stopped->isReady() && !timer.finished().isReady());
    gate.resolve();
    scheduler->queue.runUntilIdle().value();
    CHECK(stopped->tryResult()->value().quiescent && calls == 1);
    CHECK(timer.finished().tryResult()->error().code == ErrorCode::OperationCancelled);
}
} // namespace

/** @brief 所有场景使用确定性时钟和队列，无真实睡眠。 */
int main()
{
    try {
        singleAndGuards();
        fixedDelay();
        failures();
        siblingCleanup();
        rejectedAndReentrant();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
