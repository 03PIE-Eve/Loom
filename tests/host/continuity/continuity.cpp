/** @file continuity.cpp
 * @brief 通过真实的 Kernel、替换作用域和异步租约验证普通业务与可选功能的生命周期边界。
 */
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x))                                                                                                      \
            throw std::runtime_error(std::string(#x) + " at " + std::to_string(__LINE__));                             \
    } while (false)
#include "document_work.hpp"

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::testing::continuity;
const ServiceKey versionKey{"mk.version"};

/** @brief 所有任务都由测试线程驱动，未完成的任务必须有明确的外部完成信号。 */
struct Host {
    std::shared_ptr<testing::FakeScheduler> scheduler = std::make_shared<testing::FakeScheduler>();
    Kernel kernel{scheduler};

    /** @brief 推进到队列空闲，检查指定任务成功完成。 */
    template <class T> typename Task<T>::Snapshot wait(const Task<T>& task)
    {
        scheduler->runUntilIdle().value();
        const auto result = task.tryResult();
        CHECK(result && result->hasValue());
        return result;
    }

    DocumentWork work = DocumentWork::start(kernel, [this](const auto& task) { return wait(task); });

    /** @brief 模拟工作线程发出导出完成通知，并等待调用租约排空。 */
    void finishExport()
    {
        CHECK(work.finish.resolve());
        wait(work.job);
    }

    /** @brief 检查宿主关闭没有遗留实例、服务或替换占用。 */
    void close()
    {
        CHECK(wait(kernel.close())->value().quiescent);
        CHECK(kernel.snapshot().value().instances.empty());
        CHECK(kernel.services().snapshot().value().empty());
        CHECK(kernel.replacements().value().empty());
        scheduler->close();
    }
};

/** @brief 第三版暂存输出后报告激活失败。可选的弱引用由调用方保留至宿主关闭。 */
Runtime provider(int version, std::weak_ptr<int>* observed = nullptr)
{
    return Runtime([version, observed](Context context) {
        const auto service = std::make_shared<int>(version);
        if (observed)
            *observed = service;
        context.provide(versionKey, service).value();
        if (version == 3)
            return failedTask(makeError(ErrorCode::ActivationFailed, "candidate C rejected activation"));
        return completedTask();
    }, {}, {ServiceOutput::of<int>(versionKey)});
}

/** @brief 独立根实例同时消费文档和增强服务，缺少任一服务时等待。 */
Runtime registerBridge(Kernel& kernel)
{
    return kernel.registerPlugin("mk.bridge", [](Context context) {
        readDraft(context);
        return completedTask();
    }, {ServiceRequirement::of<Document>(documentKey), ServiceRequirement::of<int>(versionKey)}).value();
}

/** @brief 退役后即便已有同键服务，旧引用的同步、异步入口仍须拒绝调用。 */
void checkExpired(const ServiceRef<int>& old)
{
    const auto sync = old.withService([](int&) {});
    CHECK(!sync.hasValue() && sync.error().code == ErrorCode::StaleContext);
    const auto async = old.invoke([](int&) { return completedTask(); }).tryResult();
    CHECK(async && !async->hasValue() && async->error().code == ErrorCode::StaleContext);
}

/** @brief 提供者和桥接消费者可以同时退出，编辑器与导出器独立存活。 */
struct Enhancement {
    Instance source;
    Instance bridge;

    /** @brief 先启动增强消费者，验证服务迟到时自动就绪。 */
    static Enhancement start(Host& host, const Runtime& version, const Runtime& adapter)
    {
        const auto consumer = host.kernel.mount(adapter).value();
        host.scheduler->runUntilIdle().value();
        CHECK(consumer.snapshot().value().state == InstanceState::Pending);
        host.work.edit();
        const auto service = host.kernel.mount(version).value();
        host.wait(consumer.ready());
        return {service, consumer};
    }

    /** @brief 验证当前发布版本，并保留消费者真实的弱引用以检查退役门禁。 */
    ServiceRef<int> verify(Host& host, int expected) const
    {
        const auto context = host.wait(bridge.whenActiveAfter())->value();
        const auto ref = context.consume<int>(versionKey).value();
        CHECK(ref.withService([&](int& version) { CHECK(version == expected); }).hasValue());
        CHECK(host.kernel.services().find<int>(versionKey).hasValue());
        host.work.edit();
        return ref;
    }

    /** @brief 撤销服务后消费者重新等待，再移除消费者，核对仅保留原文档和在途导出。 */
    void disable(Host& host) const
    {
        CHECK(host.wait(source.stop())->value().quiescent);
        CHECK(bridge.snapshot().value().state == InstanceState::Pending);
        CHECK(host.wait(bridge.stop())->value().quiescent);
        CHECK(!host.kernel.services().find<int>(versionKey).hasValue());
        const auto graph = host.kernel.services().dependencyGraph().value();
        CHECK(graph.instances.size() == 2 && graph.bindings.size() == 1);
        const auto& binding = graph.bindings.front().binding;
        CHECK(binding.key.name == documentKey.name && binding.activeCalls == 1 && binding.committedLeases == 1);
        host.work.edit();
    }
};

/** @brief 在增强调用和普通导出均在途时换版，仅等待增强调用。失败时在原作用域重建旧版。 */
Enhancement replace(Host& host, const Enhancement& current, const Runtime& previous, const Runtime& candidate,
                    const Runtime& adapter, bool reject)
{
    auto& kernel = host.kernel;
    const auto old = host.wait(current.bridge.whenActiveAfter())->value().consume<int>(versionKey).value();
    Promise<void> finish;
    const auto call = old.invoke([finish](int&) { return finish.task(); });
    auto scope = kernel.reserveReplacement({previous.id()}).value();
    const std::vector<InstanceId> order{current.bridge.snapshot().value().instance,
                                        current.source.snapshot().value().instance};
    CHECK(scope.snapshot().value().closure.stopOrder == order);
    scope.prepareDefinitions({{previous.id(), candidate}}).value();
    scope.freeze().value();
    const auto stop = scope.stop();
    host.scheduler->runUntilIdle().value();
    CHECK(!stop.isReady() && !call.isReady());
    CHECK(!old.withService([](int&) {}).hasValue());
    host.work.edit();
    CHECK(finish.resolve());
    host.wait(call);
    CHECK(host.wait(stop)->value().quiescent);
    checkExpired(old);

    auto source = scope.stage(candidate).value();
    host.scheduler->runUntilIdle().value();
    CHECK(!kernel.services().find<int>(versionKey).hasValue());
    if (reject) {
        const auto failed = source.ready().tryResult();
        CHECK(failed && !failed->hasValue() && failed->error().code == ErrorCode::ActivationFailed);
        CHECK(!scope.prepareCommit().hasValue());
        CHECK(host.wait(scope.discard())->value().quiescent);
        host.work.edit();
        source = scope.stage(previous).value();
    }
    const auto bridge = scope.stage(adapter).value();
    host.wait(source.ready());
    host.wait(bridge.ready());
    host.work.edit();
    scope.prepareCommit(reject ? ReplacementCommitMode::Recovery : ReplacementCommitMode::Candidate).value();
    scope.commitPrepared().value();
    CHECK(!kernel.services().find<int>(versionKey).hasValue());
    scope.release().value();
    host.scheduler->runUntilIdle().value();
    CHECK(kernel.replacements().value().empty());
    CHECK(kernel.checkMount(previous).hasValue() == reject);
    CHECK(kernel.checkMount(candidate).hasValue() != reject);
    checkExpired(old);
    return {source, bridge};
}

/** @brief 覆盖无增强、启用 A、热换 B、C 失败恢复 B、全部撤销和导出完成。 */
void upgrade()
{
    Host host;
    const auto a = host.kernel.registerRuntime("mk.optional", provider(1)).value();
    const auto b = provider(2), c = provider(3);
    const auto adapter = registerBridge(host.kernel);
    const auto first = Enhancement::start(host, a, adapter);
    const auto refA = first.verify(host, 1);
    const auto second = replace(host, first, a, b, adapter, false);
    const auto refB = second.verify(host, 2);
    const auto restored = replace(host, second, b, c, adapter, true);
    const auto recovered = restored.verify(host, 2);
    checkExpired(refA);
    checkExpired(refB);
    restored.disable(host);
    checkExpired(recovered);
    host.finishExport();
    host.close();
}

/** @brief 复用同一对工厂启停一万轮，每轮核实对象已析构、旧引用失效且导出仍在途。 */
void cycles()
{
    std::weak_ptr<int> observed;
    Host host;
    const auto version = host.kernel.registerRuntime("mk.optional", provider(1, &observed)).value();
    const auto adapter = registerBridge(host.kernel);
    for (int i = 0; i < 10'000; ++i) {
        const auto pair = Enhancement::start(host, version, adapter);
        const auto old = pair.verify(host, 1);
        CHECK(!observed.expired());
        pair.disable(host);
        CHECK(observed.expired() && host.scheduler->pending() == 0);
        checkExpired(old);
        const auto state = host.kernel.snapshot().value();
        CHECK(state.runtimes == 4 && state.instances.size() == 2 && !state.deliveryBlocked);
    }
    host.finishExport();
    host.close();
}

/** @brief 对照组仅在运行中直接消费一次，增强停用会波及编辑器和正在导出的消费者。 */
void direct()
{
    Host host;
    const auto version = host.kernel.registerRuntime("mk.optional", provider(1)).value();
    const auto source = host.kernel.mount(version).value();
    host.wait(source.ready());
    const auto initial = host.work.editor.identity().value();
    const auto editor = host.kernel.findInstance(initial.instance).value();
    const auto old = host.work.editor.consume<int>(versionKey).value();
    const std::vector<InstanceId> order{host.work.exporter.identity().value().instance, initial.instance,
                                        source.snapshot().value().instance};
    CHECK(host.kernel.replacementClosure({version.id()}).value().stopOrder == order);
    const auto stop = source.stop();
    host.scheduler->runUntilIdle().value();
    CHECK(!stop.isReady() && !host.work.job.isReady());
    host.finishExport();
    CHECK(host.wait(stop)->value().quiescent);
    const auto after = editor.snapshot().value();
    CHECK(after.state == InstanceState::Active && after.instance == initial.instance && after.epoch > initial.epoch);
    CHECK(!host.work.editor.identity().hasValue() && !host.work.exporter.identity().hasValue());
    checkExpired(old);
    host.close();
}
} // namespace

/** @brief 按 CTest 场景执行，失败时输出断言和行号。 */
int main(int argc, char** argv)
{
    try {
        CHECK(argc == 2);
        const std::string name = argv[1];
        if (name == "upgrade")
            upgrade();
        else if (name == "direct")
            direct();
        else if (name == "cycles")
            cycles();
        else
            throw std::invalid_argument("unknown continuity scenario");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
