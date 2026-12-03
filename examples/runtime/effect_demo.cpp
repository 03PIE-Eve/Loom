/**
 * @file effect_demo.cpp
 * @brief 演示 effect 异步清理及超时观察。
 */
#include <plugin_runtime/effect.hpp>
#include <plugin_runtime/observation.hpp>
#include <plugin_runtime/testing/fake_clock.hpp>
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <iostream>
#include <memory>

/**
 * @brief 演示异步清理等待、超时观察及最终资源释放。
 * @return 每个演示步骤均成功时返回 0，否则返回失败步骤编号。
 */
int main()
{
    using namespace std::chrono_literals;
    // 以手动调度器和虚拟时钟演示异步清理及超时观察。
    auto scheduler = std::make_shared<plugin_runtime::testing::FakeScheduler>();
    plugin_runtime::testing::FakeClock clock;
    plugin_runtime::EffectScope scope(scheduler);
    plugin_runtime::Promise<void> releaseGate;
    auto effect = scope.effect([&](plugin_runtime::EffectSetupContext setup) {
        auto first = setup.addCleanup([] {
            std::cout << "Resource 1 released\n";
            return plugin_runtime::completedTask();
        });
        if (!first.hasValue()) return plugin_runtime::failedTask(first.error());
        auto second = setup.addCleanup([&] {
            std::cout << "Resource 2 waiting for asynchronous release\n";
            return releaseGate.task();
        });
        if (!second.hasValue()) return plugin_runtime::failedTask(second.error());
        return plugin_runtime::completedTask();
    }, "demo.resources");
    if (!effect.hasValue() || !scheduler->runUntilIdle().hasValue()) return 1;
    auto closed = scope.close();
    if (!scheduler->runUntilIdle().hasValue()) return 2;
    // 超时只结束本次观察，不会取消仍在等待的资源清理。
    auto observed = plugin_runtime::observeFor(closed, clock, 10ms);
    if (!clock.advance(10ms).hasValue()) return 3;
    if (observed.tryResult()->value().state != plugin_runtime::ObservationState::TimedOut || closed.isReady()) return 4;
    std::cout << "Observation timed out; cleanup remains pending\n";
    releaseGate.resolve();
    if (!scheduler->runUntilIdle().hasValue()) return 5;
    return closed.isReady() && closed.tryResult()->value().quiescent ? 0 : 6;
}
