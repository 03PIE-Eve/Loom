/** @file runtime_baseline.cpp
 * @brief 通过公开 Core 接口分段采集批量挂载与依赖图的调度量及耗时。
 */
#include <plugin_runtime/kernel.hpp>
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace plugin_runtime;
using Clock = std::chrono::steady_clock;

/** @brief 以同一单调时钟读取当前阶段的整批耗时。 */
auto elapsed(Clock::time_point start)
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
}

/** @brief 将图的局部节点号映射到本批唯一服务键。 */
ServiceKey key(unsigned index)
{
    return {"node." + std::to_string(index)};
}

/** @brief 登记定义，按拓扑顺序返回将要挂载的工厂，并累计预期的提交租约数。 */
std::vector<Runtime> define(Kernel& kernel, std::string_view shape, unsigned size, std::size_t& edges)
{
    std::vector<Runtime> batch;
    if (shape == "plain") {
        const auto start = [](Context) { return completedTask(); };
        const auto a = kernel.registerPlugin("a", start).value();
        const auto b = kernel.registerPlugin("b", start).value();
        for (unsigned i = 0; i < size; ++i)
            batch.push_back(i % 2 ? b : a);
        return batch;
    }

    for (unsigned i = 0; i < size; ++i) {
        std::vector<ServiceRequirement> inputs;
        const auto needs = [&](unsigned parent) { inputs.push_back(ServiceRequirement::of<int>(key(parent))); };
        if (shape == "diamond") {
            if (i % 4 == 3) {
                needs(i - 2);
                needs(i - 1);
            } else if (i % 4 != 0) {
                needs(i - i % 4);
            }
        } else if (i != 0) {
            needs(shape == "chain" ? i - 1 : 0);
        }
        edges += inputs.size();
        const auto output = key(i);
        batch.push_back(kernel.registerPlugin(output.name, [output](Context ctx) {
            ctx.provide(output, std::make_shared<int>(0)).value();
            return completedTask();
        }, std::move(inputs), {ServiceOutput::of<int>(output)}).value());
    }
    return batch;
}

/** @brief 对一个独立内核执行单轮采样，在各计时区间外验证实际生命周期。 */
void measure(unsigned round, std::string_view shape, unsigned size)
{
    auto scheduler = std::make_shared<testing::FakeScheduler>();
    Kernel kernel(scheduler);
    std::size_t edges = 0;
    const auto batch = define(kernel, shape, size, edges);
    std::vector<Instance> instances;
    instances.reserve(size);
    const auto mount = Clock::now();
    for (const auto& runtime : batch)
        instances.push_back(kernel.mount(runtime).value());
    const auto mountNs = elapsed(mount);
    const auto queued = scheduler->pending();

    const auto start = Clock::now();
    const auto startSteps = scheduler->runUntilIdle(1000000).value();
    const auto startNs = elapsed(start);
    std::size_t leases = 0;
    for (const auto& instance : instances) {
        const auto active = instance.snapshot().value();
        if (active.state != InstanceState::Active || active.deliveryBlocked)
            throw std::runtime_error("instance not active");
        leases += active.committedLeases;
    }
    const auto bindings = kernel.services().snapshot().value().size();
    if (leases != edges || bindings != (edges ? size : 0))
        throw std::runtime_error("unexpected service graph");

    const int calls = edges ? 1000 : 0;
    std::chrono::nanoseconds::rep callsNs = 0;
    if (calls) {
        const auto active = instances[1].whenActiveAfter().tryResult();
        if (!active) throw std::runtime_error("consumer not ready");
        const auto ref = active->value().consume<int>(key(0)).value();
        const auto begin = Clock::now();
        for (int i = 0; i < calls; ++i)
            ref.withService([](int& value) { ++value; }).value();
        callsNs = elapsed(begin);
        ref.withService([calls](int& value) {
            if (value != calls) throw std::runtime_error("service call count mismatch");
        }).value();
    }

    const auto close = Clock::now();
    const auto closed = kernel.close();
    const auto closeSteps = scheduler->runUntilIdle(1000000).value();
    const auto closeNs = elapsed(close);
    const auto report = closed.tryResult();
    const auto graph = kernel.services().dependencyGraph().value();
    if (!report || !report->value().quiescent || !report->value().errors.empty() ||
        !kernel.snapshot().value().instances.empty() || !graph.instances.empty() || !graph.bindings.empty())
        throw std::runtime_error("incomplete shutdown");
    std::cout << round << ',' << shape << ',' << size << ',' << leases << ',' << bindings << ','
              << queued << ',' << startSteps << ',' << closeSteps << ',' << mountNs << ',' << startNs << ','
              << calls << ',' << callsNs << ',' << closeNs << '\n';
}
} // namespace

/** @brief 接受可选的轮数，输出逐次测量的 CSV。 */
int main(int argc, char** argv)
{
    unsigned repeats = 1;
    if (argc > 1) {
        const std::string_view arg(argv[1]);
        const auto end = arg.data() + arg.size();
        const auto parsed = std::from_chars(arg.data(), end, repeats);
        if (argc != 2 || parsed.ec != std::errc{} || parsed.ptr != end || repeats == 0) {
            std::cerr << "usage: plugin_runtime_baseline [positive-repeat-count]\n";
            return EXIT_FAILURE;
        }
    }
    try {
        std::cout << "round,shape,instances,leases,bindings,initial_queue,start_steps,close_steps,"
                     "mount_ns,start_ns,calls,calls_ns,close_ns\n";
        for (unsigned i = 0; i < repeats; ++i) {
            for (unsigned n = 1; n <= 4096; n *= 2)
                measure(i + 1, "plain", n);
            measure(i + 1, "chain", 32);
            measure(i + 1, "fanout", 257);
            measure(i + 1, "diamond", 256);
        }
        return std::cout.flush() ? EXIT_SUCCESS : EXIT_FAILURE;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
