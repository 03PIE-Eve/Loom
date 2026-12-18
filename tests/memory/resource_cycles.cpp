/** @file resource_cycles.cpp
 * @brief 在同一内核内连续更新、注入或启停，在排空点核对实例树、异步调用和订阅。
 */
#include <plugin_runtime/event.hpp>
#include <plugin_runtime/kernel.hpp>
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

#if defined(__SANITIZE_ADDRESS__) && defined(__linux__)
/** @brief GCC 的 libasan 导出此分配器读数，统计仍交给调用方的字节，不含隔离区。 */
extern "C" std::size_t __sanitizer_get_current_allocated_bytes();
#endif

namespace {
using namespace plugin_runtime;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

/** @brief 一个稳定的外部服务和事件源。每次激活都必须重新订阅、消费并发布自己的代次对象。 */
struct Scene {
    std::shared_ptr<testing::FakeScheduler> scheduler = std::make_shared<testing::FakeScheduler>();
    Kernel kernel{scheduler};
    EventBus<int> events{scheduler};
    ProviderHandle input = kernel.services().stage({"input"}, std::make_shared<int>(0)).value();
    std::weak_ptr<int> output;
    std::optional<Task<void>> call;
    int started = 0, cleaned = 0, received = 0;
    Runtime reader = kernel.registerPlugin("reader", [this](Context ctx) {
        CHECK(output.expired());
        auto marker = std::make_shared<int>(++started);
        output = marker;
        ctx.provide({"output"}, marker).value();
        const auto service = ctx.consume<int>({"input"}).value();
        events.on(ctx, {"request"}, [this, service](const int& sequence) {
            ++received;
            call.emplace(service.invoke([sequence](int& previous) {
                CHECK(sequence == ++previous);
                return completedTask();
            }));
            return Result<EventDecision<int>>::success(EventDecision<int>::Continue());
        }).value();
        ctx.onCleanup([this](CleanupContext) {
            ++cleaned;
            return completedTask();
        }).value();
        return completedTask();
    }, {ServiceRequirement::of<int>({"input"})}, {ServiceOutput::of<int>({"output"})}).value();

    /** @brief 用已接受但尚未在 owner 结算的异步调用进入换代或停止窗口。 */
    void request(int round)
    {
        CHECK(!output.expired() && !call);
        events.emit({"request"}, round).value();
        CHECK(received == round && call && !call->isReady());
        CHECK(input.snapshot().value().activeCalls == 1);
    }

    /** @brief 每轮只保留当前回执，排空后立即核实真实清理结果。 */
    void stop(const Instance& instance)
    {
        const auto task = instance.stop();
        scheduler->runUntilIdle().value();
        const auto report = task.tryResult();
        CHECK(report && report->hasValue() && report->value().quiescent && report->value().errors.empty());
        CHECK(instance.snapshot().value().state == InstanceState::Disposed && output.expired());
        output.reset();
    }

    /** @brief 输出每百轮的同相位读数及最终关闭读数。未启用分配器检测时记为缺测。 */
    void sample(const std::string& mode, int round, bool closed = false)
    {
        const auto tree = kernel.snapshot(KernelView::Tree).value();
        const auto bindings = kernel.services().snapshot().value();
        const auto bus = events.snapshot().value();
        std::size_t children = 0, leases = 0, calls = 0;
        for (const auto& actor : tree.instances) {
            CHECK(actor.state == InstanceState::Active && !actor.deliveryBlocked && !actor.quarantined);
            children += actor.children;
            leases += actor.committedLeases;
        }
        for (const auto& binding : bindings) {
            CHECK(binding.state == BindingState::Published && !binding.deliveryBlocked);
            CHECK(binding.committedLeases == (binding.key.name == "input" ? leases : 0));
            calls += binding.activeCalls;
        }
        const bool pending = call && !call->isReady();
        std::cout << mode << ',' << round << ',' << closed << ',' << tree.instances.size() << ',' << children
                  << ',' << bindings.size() << ',' << leases << ',' << bus.liveListeners << ',' << bus.activeDispatches
                  << ',' << calls << ',' << pending << ',' << scheduler->pending() << ',' << started << ',' << cleaned
                  << ',' << received << ',';
#if defined(__SANITIZE_ADDRESS__) && defined(__linux__)
        std::cout << __sanitizer_get_current_allocated_bytes();
#else
        std::cout << '-';
#endif
        std::cout << std::endl;

        const std::size_t active = !closed && mode == "update";
        const std::size_t roots = !closed && mode != "stop";
        CHECK(!tree.deliveryBlocked && tree.instances.size() == roots && children == 0);
        CHECK(bindings.size() == (closed ? 0 : 1 + active) && leases == active);
        CHECK(bus.liveListeners == active && !bus.deliveryBlocked && bus.activeDispatches == 0);
        CHECK(!pending && !calls && !scheduler->pending() && received == round);
        CHECK(started == round + (mode == "update" ? 1 : 0) && cleaned == started - static_cast<int>(active));
    }

    /** @brief 更新保留同一实例，注入只保留父代，停止每轮都从空树开始。 */
    void run(const std::string& mode, int rounds, int& round)
    {
        events.declare({"request"}, EventMode::Emit).value();
        input.publish().value();
        std::optional<Instance> root;
        std::optional<Context> parent;
        if (mode == "update") root.emplace(kernel.mount(reader).value());
        if (mode == "inject") {
            const auto factory = kernel.registerPlugin("parent", [](Context) { return completedTask(); }).value();
            root.emplace(kernel.mount(factory).value());
        }
        scheduler->runUntilIdle().value();
        if (mode == "inject") {
            const auto ready = root->whenActiveAfter().tryResult();
            CHECK(ready && ready->hasValue());
            parent.emplace(ready->value());
        }
        for (round = 1; round <= rounds; ++round) {
            if (mode == "update") {
                request(round);
                const auto operation = root->update(std::to_string(round), static_cast<ConfigRevision>(round)).value();
                scheduler->runUntilIdle().value();
                const auto result = operation.target.tryResult();
                CHECK(result && result->value().outcome == StableOutcome::Active);
                CHECK(result->value().epoch == static_cast<Epoch>(round + 1));
            } else {
                const auto actor = parent ? parent->inject(reader).value() : kernel.mount(reader).value();
                scheduler->runUntilIdle().value();
                CHECK(actor.ready().isReady() && actor.ready().tryResult()->hasValue());
                request(round);
                stop(actor);
            }
            if (round % 100 == 0) sample(mode, round);
            CHECK(call->isReady() && call->tryResult()->hasValue());
            call.reset();
        }
        if (root) stop(*root);
        parent.reset();
        root.reset();
        input.retire().value();
        scheduler->runUntilIdle().value();
        input.release().value();
        const auto shutdown = kernel.close();
        scheduler->runUntilIdle().value();
        const auto report = shutdown.tryResult();
        CHECK(report && report->hasValue() && report->value().quiescent && report->value().errors.empty());
        sample(mode, rounds, true);
        scheduler->close();
    }
};
} // namespace

/** @brief 每个场景独立进程，失败时保留出错轮次及此前所有采样。 */
int main(int argc, char** argv)
{
    const bool stress = argc == 3 && std::string(argv[2]) == "--stress";
    if (argc != 2 && !stress) return EXIT_FAILURE;
    const std::string mode = argv[1];
    if (mode != "update" && mode != "inject" && mode != "stop") return EXIT_FAILURE;
    int round = 0;
    try {
        Scene scene;
        scene.run(mode, stress ? 100000 : 10000, round);
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << mode << " round=" << round << ' ' << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
