/** @file main.cpp
 * @brief 同一份源码在平台构建树和独立安装树验证测试夹具，不依赖宿主或 Qt。
 */
#include <plugin_runtime/registration.hpp>
#include <plugin_runtime/scoped_timer.hpp>
#include <plugin_runtime/testing/fixture.hpp>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <vector>

using namespace plugin_runtime;
using namespace std::chrono_literals;
using testing::Fixture;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)

namespace {
/** @brief 用实际挂载路径重放晚到、首次激活失败、重试、换服务和父停止。 */
std::vector<InstanceState> replay()
{
    Fixture fixture;
    std::vector<InstanceState> trace;
    std::vector<int> values;
    std::optional<Instance> child;
    Runtime feature([&](Context context) {
        context.consume<int>({"value"}).value().withService([&](int& i) { values.push_back(i); }).value();
        if (values.size() == 1) return failedTask(makeError(ErrorCode::ActivationFailed, "first activation"));
        return completedTask();
    }, {ServiceRequirement::of<int>({"value"})});
    const auto runtime = fixture.kernel.registerPlugin("parent", [&](Context context) {
        child.emplace(context.inject(feature).value());
        return completedTask();
    }).value();
    const auto parent = fixture.kernel.mount(runtime).value();
    const auto record = [&] {
        fixture.drain().value();
        CHECK(child.has_value());
        trace.push_back(child->snapshot().value().state);
    };
    record();
    const auto epoch = parent.snapshot().value().epoch;
    const auto first = fixture.publish({"value"}, std::make_shared<int>(1)).value();
    record();
    child->retry().value();
    record();
    fixture.withdraw(first).value();
    record();
    const auto second = fixture.publish({"value"}, std::make_shared<int>(2)).value();
    record();
    CHECK(parent.snapshot().value().epoch == epoch);
    const auto stopped = parent.stop();
    record();
    CHECK(stopped.isReady() && stopped.tryResult()->value().quiescent);
    CHECK(values == std::vector<int>({1, 1, 2}));
    fixture.withdraw(second).value();
    fixture.finish().value();
    return trace;
}

/** @brief 队列排空不代表清理完成，失败后仍须保留原调用方及其租约。 */
void blockedCleanup()
{
    Fixture fixture;
    Promise<void> gate;
    auto service = fixture.publish({"store"}, std::make_shared<int>(42)).value();
    auto plugin = fixture.kernel.registerPlugin("writer", [&](Context context) {
        context.onCleanup([&](CleanupContext) { return gate.task(); }, "flush").value();
        return completedTask();
    }, {ServiceRequirement::of<int>({"store"})}).value();
    auto instance = fixture.kernel.mount(plugin).value();
    fixture.drain().value();
    const auto id = instance.snapshot().value().instance;
    CHECK(fixture.withdraw(service).error().code == ErrorCode::ContextClosing);
    const auto pending = fixture.finish();
    CHECK(pending.error().code == ErrorCode::CleanupFailed);
    CHECK(pending.error().message.find("instance=" + std::to_string(id.value())) != std::string::npos);
    CHECK(pending.error().message.find("leases=1") != std::string::npos);
    CHECK(pending.error().message.find("effect=flush") != std::string::npos);
    CHECK(pending.error().message.find("service=store") != std::string::npos);
    gate.resolve();
    fixture.withdraw(service).value();
    fixture.finish().value();
}

/** @brief 通过安装树的 Core 导入库运行实际周期任务，停止后注册和唤醒同时失效。 */
void scopedResources()
{
    Fixture fixture;
    std::function<bool()> active;
    int calls = 0;
    const auto runtime = fixture.kernel.registerPlugin("counter", [&](Context owner) {
        const auto route = registerOwned(owner, "tick", [&](OperationId, std::function<bool()> allowed) {
            active = std::move(allowed);
            return Result<void>::success();
        }, [&](OperationId) {
            active = {};
            return completedTask();
        });
        if (!route.hasValue()) return failedTask(route.error());
        return route.value().ready();
    }).value();
    const auto instance = fixture.kernel.mount(runtime).value();
    fixture.drain().value();
    const auto ready = instance.whenActiveAfter().tryResult();
    CHECK(ready && ready->hasValue() && active && active());
    const auto timer = ScopedTimer::interval(ready->value(), fixture.scheduler, fixture.clock, 1ms,
        [&](CancellationToken) {
            if (active && active()) ++calls;
            return completedTask();
        }).value();
    fixture.drain().value();
    CHECK(timer.ready().isReady() && timer.ready().tryResult()->hasValue());
    fixture.advance(1ms).value();
    CHECK(calls == 1);
    const auto stopped = instance.stop();
    fixture.drain().value();
    CHECK(stopped.isReady() && stopped.tryResult()->value().quiescent && !active);
    fixture.advance(10ms).value();
    CHECK(calls == 1);
    fixture.finish().value();
}

/** @brief 预算覆盖时钟与后续队列，拒绝一次投递后仍能继续接收任务。 */
void delivery()
{
    Fixture fixture;
    int calls = 0;
    fixture.scheduler->rejectNext();
    auto rejected = completedTask().thenOn(fixture.scheduler, [&](const Result<void>&) { ++calls; });
    CHECK(rejected.isReady() && rejected.tryResult()->error().code == ErrorCode::SchedulerClosed);
    CHECK(fixture.scheduler->isOpen() && calls == 0);
    fixture.clock->after(5ms, {[&] { CHECK(fixture.scheduler->post({[&] { ++calls; }, {}})); }, {}}).value();
    CHECK(fixture.advance(4ms).value() == 0);
    CHECK(fixture.advance(1ms, 1).error().code == ErrorCode::StepLimitExceeded);
    CHECK(calls == 0 && fixture.drain(1).value() == 1 && calls == 1);
    const auto timer = fixture.clock->after(1ms, {[release = std::shared_ptr<int>(nullptr, [&](int*) {
        fixture.scheduler->post({[&] { ++calls; }, {}});
    })] { (void)release; }, {}}).value();
    CHECK(fixture.finish().error().message.find("timers=1") != std::string::npos);
    CHECK(timer.cancel());
    fixture.finish().value();
    CHECK(calls == 2);
}
} // namespace

/** @brief 两次独立运行均须得到相同且符合契约的状态序列。 */
int main()
{
    try {
        const std::vector<InstanceState> expected{InstanceState::Pending, InstanceState::Failed, InstanceState::Active,
                                                  InstanceState::Pending, InstanceState::Active, InstanceState::Disposed};
        CHECK(replay() == expected);
        CHECK(replay() == expected);
        blockedCleanup();
        scopedResources();
        delivery();
        std::cout << "Fixture: Pending -> Failed -> Active -> Pending -> Active -> Disposed (twice)\n";
        return EXIT_SUCCESS;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return EXIT_FAILURE;
    }
}
