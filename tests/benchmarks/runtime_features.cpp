/** @file runtime_features.cpp
 * @brief 以相同输入测量同步事件、生命周期订阅和局部配置更新的工作量及耗时。
 */
#include <plugin_runtime/event.hpp>
#include <plugin_runtime/kernel.hpp>
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace plugin_runtime;
using testing::FakeScheduler;
using Clock = std::chrono::steady_clock;
constexpr unsigned population = 64;

/** @brief 统一输出整批纳秒数。队列、依赖评估和回调均按本阶段增量计。 */
void sample(const char* name, unsigned operations, Clock::duration duration, std::size_t steps,
            std::uint64_t evaluations, std::size_t callbacks, std::size_t events)
{
    std::cout << name << ',' << operations << ',' << steps << ',' << evaluations << ',' << callbacks << ','
              << events << ',' << std::chrono::duration_cast<std::chrono::nanoseconds>(duration).count() << '\n';
}

/** @brief 必须在关闭回执确认静止后才能接纳本轮样本。 */
template<class T> void finish(T& owner, FakeScheduler& scheduler)
{
    const auto closed = owner.close();
    scheduler.runUntilIdle().value();
    const auto report = closed.tryResult();
    if (!report || !report->value().quiescent || !report->value().errors.empty() || scheduler.pending())
        throw std::runtime_error("incomplete shutdown");
}

/** @brief 对同一键同步投递，排除注册与注销的成本。 */
void emitEvents(bool enabled)
{
    const auto scheduler = std::make_shared<FakeScheduler>();
    EffectScope scope(scheduler);
    EventBus<int> bus(scheduler);
    const EventKey key{"bench"};
    bus.declare(key, EventMode::Emit).value();
    unsigned count = 0;
    const unsigned listeners = enabled ? 8 : 0;
    for (unsigned i = 0; i < listeners; ++i) {
        bus.on(scope, key, [&](const int& payload) {
            count += payload;
            return Result<EventDecision<int>>::success(EventDecision<int>::Continue());
        }).value();
    }
    scheduler->runUntilIdle().value();
    const auto start = Clock::now();
    for (unsigned i = 0; i < 1000; ++i)
        bus.emit(key, 1).value();
    const auto duration = Clock::now() - start;
    if (count != listeners * 1000 || scheduler->pending())
        throw std::runtime_error("unexpected synchronous dispatch");
    finish(scope, *scheduler);
    const auto snapshot = bus.snapshot().value();
    if (snapshot.liveListeners || snapshot.activeDispatches)
        throw std::runtime_error("retained listeners");
    sample("emit", 1000, duration, 0, 0, count, 1000);
}

/** @brief 在同一批常驻实例中只修改一个目标，独立核对重启、原位提交和订阅增量。 */
void updates(bool enabled)
{
    const auto scheduler = std::make_shared<FakeScheduler>();
    Kernel kernel(scheduler);
    EffectScope owner(scheduler);
    std::uint64_t cursor = 0;
    std::size_t batches = 0;
    if (enabled) {
        kernel.observeLifecycle(owner, [&](const LifecycleBatch& batch) {
            ++batches;
            for (const auto& event : batch.events) {
                if (event.sequence != ++cursor)
                    throw std::runtime_error("out of order lifecycle events");
            }
        }).value();
        scheduler->runUntilIdle().value();
    }
    unsigned starts = 0, prepares = 0;
    std::optional<ConfigCell<std::string>> target;
    const auto plugin = kernel.registerPlugin("editable", [&](Context context) {
        ++starts;
        auto cell = context.bindConfig<std::string>(context.config(),
            [&](const auto& current, const auto& previous, const auto& next) {
                if (current != previous) throw std::runtime_error("stale configuration");
                ++prepares;
                return Result<std::string>::success(next);
            }).value();
        if (context.config() != "unchanged") target = cell;
        return completedTask();
    }).value();
    std::vector<Instance> instances;
    instances.reserve(population);
    const auto begin = Clock::now();
    for (unsigned i = 0; i < population; ++i)
        instances.push_back(kernel.mount(plugin, i ? "unchanged" : "0").value());
    const auto initialSteps = scheduler->runUntilIdle().value();
    const auto mounted = Clock::now() - begin;
    const auto evaluations = [&] { return kernel.services().dependencyEvaluationCount().value(); };
    if (starts != population || !target || !instances.front().supportsInPlace().value())
        throw std::runtime_error("unexpected startup");
    sample("mount", population, mounted, initialSteps, evaluations(), batches, cursor);

    ConfigRevision version = 1;
    for (bool inPlace : {false, true}) {
        const auto before = evaluations();
        const auto events = cursor;
        const auto callbacks = batches;
        std::size_t steps = 0;
        std::vector<OperationHandle> receipts;
        receipts.reserve(population);
        const auto& instance = instances.front();
        const auto start = Clock::now();
        for (unsigned i = 0; i < population; ++i) {
            const auto config = std::to_string(version);
            auto result = inPlace ? instance.updateInPlace(config, version) : instance.update(config, version);
            receipts.push_back(result.value());
            ++version;
            steps += scheduler->runUntilIdle().value();
        }
        const auto duration = Clock::now() - start;
        for (unsigned i = 0; i < population; ++i) {
            const auto report = receipts[i].target.tryResult();
            if (!report || report->value().outcome != StableOutcome::Active ||
                report->value().revision != version - population + i + 1 ||
                report->value().epoch != (inPlace ? population + 1 : i + 2))
                throw std::runtime_error("configuration did not settle");
        }
        const auto value = target->read();
        if (!value || *value != std::to_string(version - 1) || starts != population * 2 ||
            prepares != (inPlace ? population : 0))
            throw std::runtime_error("unexpected configuration value or activation");
        for (unsigned i = 1; i < population; ++i) {
            const auto snapshot = instances[i].snapshot().value();
            if (snapshot.epoch != 1 || snapshot.revision != 1 || snapshot.state != InstanceState::Active)
                throw std::runtime_error("unrelated instance changed");
        }
        const auto snapshot = kernel.lifecycleSnapshot().value();
        if (snapshot.cursor != cursor || snapshot.lostThrough || snapshot.observerFailures)
            throw std::runtime_error("inconsistent observation");
        sample(inPlace ? "in_place" : "restart", population, duration, steps, evaluations() - before,
               batches - callbacks, cursor - events);
    }
    finish(kernel, *scheduler);
    finish(owner, *scheduler);
    if (target->read() || !kernel.snapshot().value().instances.empty())
        throw std::runtime_error("retained configuration");
}
} // namespace

/** @brief 每次以新进程独立执行无订阅或启用订阅的一轮。 */
int main(int argc, char** argv)
{
    const std::string_view mode = argc == 2 ? argv[1] : "";
    if (mode != "off" && mode != "on") {
        std::cerr << "usage: plugin_runtime_features off|on\n";
        return EXIT_FAILURE;
    }
    try {
        std::cout << "shape,operations,steps,evaluations,callbacks,events,elapsed_ns\n";
        emitEvents(mode == "on");
        updates(mode == "on");
        return std::cout.flush() ? EXIT_SUCCESS : EXIT_FAILURE;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
