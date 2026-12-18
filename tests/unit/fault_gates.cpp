/** @file fault_gates.cpp
 * @brief 用真实内核、手动队列和跨线程完成闸门复演父代撤销、发布前取消与在途撤供。
 */
#include <plugin_runtime/testing/fixture.hpp>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>

using namespace plugin_runtime;

namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(std::string(#expr) + " at " + std::to_string(__LINE__)); } while (false)

/** @brief 保存每次注入的队列位置和真实状态，失败时可按同一序列复演。 */
struct Run {
    testing::Fixture app;
    std::ostringstream trace;
    std::size_t owner = 0;

    /** @brief 只在两个闸门之间排空已接受的任务，保留尚未完成的异步源。 */
    void drain(const char* action)
    {
        trace << "\nowner=" << owner << " " << action;
        owner += app.drain().value();
        const auto view = app.kernel.lifecycleSnapshot().value();
        trace << " -> " << owner << " instances=" << view.instances.size() << " bindings=" << view.bindings.size();
        for (const auto& actor : view.instances)
            trace << " instance=" << actor.instance.value() << " epoch=" << actor.epoch
                  << " op=" << actor.operation.value() << " state=" << static_cast<int>(actor.state)
                  << " blocked=" << actor.deliveryBlocked;
        for (const auto& binding : app.kernel.services().snapshot().value())
            trace << " binding=" << binding.id.value() << " realm=" << binding.key.realm.value()
                  << " state=" << static_cast<int>(binding.state) << " calls=" << binding.activeCalls
                  << " leases=" << binding.committedLeases;
    }
};

/** @brief 外线程完成源任务，返回后 owner 仍未处理投递，晚到的第二次完成必须被拒绝。 */
void complete(const Promise<void>& gate)
{
    bool accepted = false;
    std::thread worker([&] { accepted = gate.resolve(); });
    worker.join();
    CHECK(accepted && !gate.reject(makeError(ErrorCode::OperationCancelled, "late")));
}

/** @brief 取回已结算的不可变结果，同时允许核对重入得到的回执是否共享该结果。 */
template<class T> typename Task<T>::Snapshot result(const Task<T>& task)
{
    const auto snapshot = task.tryResult();
    CHECK(snapshot);
    return snapshot;
}

/** @brief 子代只取得 x 时撤父，错误域的 y 与父停止后到达的正确 y 均不得触发激活。 */
void cancelParent(Run& run)
{
    auto& app = run.app;
    const auto realm = app.kernel.services().createRealm().value();
    const auto other = app.publish({"y"}, std::make_shared<int>(0)).value();
    int starts = 0;
    std::optional<Instance> child;
    Runtime leaf([&](Context) {
        ++starts;
        return completedTask();
    }, {ServiceRequirement::of<int>({"x"}), ServiceRequirement::of<int>({"y"})});
    const auto root = app.kernel.registerPlugin("parent", [&](Context ctx) {
        child.emplace(ctx.isolate("y", realm).value().inject(leaf).value());
        return completedTask();
    }).value();
    const auto parent = app.kernel.mount(root).value();
    run.drain("mount with y in wrong realm");
    CHECK(child && result(parent.ready())->hasValue());
    const auto x = app.publish({"x"}, std::make_shared<int>(1)).value();
    run.drain("supply x");
    const auto required = child->dependencies().value();
    CHECK(required.size() == 2 && required[0].key.name == "x" && !required[0].error);
    CHECK(required[1].key.realm == realm && required[1].error && required[1].error->code == ErrorCode::DependencyMissing);
    CHECK(child->snapshot().value().state == InstanceState::Pending && !child->ready().isReady());
    CHECK(starts == 0 && x.snapshot().value().committedLeases == 0);
    const auto stopped = parent.stop();
    run.drain("stop parent");
    CHECK(result(stopped)->value().quiescent && result(child->ready())->error().code == ErrorCode::OperationCancelled);
    const auto y = app.publish({"y", 1, realm}, std::make_shared<int>(2)).value();
    run.drain("supply y in child realm");
    CHECK(starts == 0 && child->snapshot().value().state == InstanceState::Disposed);
    CHECK(child->snapshot().value().epoch == 0 && app.kernel.snapshot(KernelView::Tree).value().instances.empty());
    CHECK(x.snapshot().value().committedLeases == 0 && y.snapshot().value().committedLeases == 0);
    for (const auto& output : {x, y, other}) app.withdraw(output).value();
    app.finish().value();
}

/** @brief 在准备完成投递前后取消发布，拒投终态通知也不得泄露候选或重复清理。 */
void cancelOutput(Run& run, bool held)
{
    auto& app = run.app;
    Promise<void> prepare, cleanup;
    std::weak_ptr<int> resource;
    int cleanups = 0, starts = 0, publications = 0, receipts = 0;
    EffectScope owner(app.scheduler);
    app.kernel.observeLifecycle(owner, [&](const LifecycleBatch& batch) {
        for (const auto& event : batch.events)
            if (event.kind == LifecycleKind::BindingPublished) ++publications;
    }).value();
    const auto reader = app.kernel.registerPlugin("reader", [&](Context) {
        ++starts;
        return completedTask();
    }, {ServiceRequirement::of<int>({"candidate"})}).value();
    const auto external = app.kernel.mount(reader).value();
    const auto group = app.kernel.holdPublication().value();
    const auto writer = app.kernel.registerPlugin("writer", [&](Context ctx) {
        auto output = std::make_shared<int>(1);
        resource = output;
        ctx.provide({"candidate"}, output).value();
        ctx.onCleanup([&](CleanupContext) {
            ++cleanups;
            return cleanup.task();
        }).value();
        return prepare.task();
    }, {}, {ServiceOutput::of<int>({"candidate"})}).value();
    const auto candidate = app.kernel.mountHeld(group, writer).value();
    const auto operation = candidate.operation().value();
    const auto observed = operation.target.thenOn(app.scheduler, [&](const Result<StableReport>& response) {
        ++receipts;
        CHECK(response.value().outcome == (held ? StableOutcome::Active : StableOutcome::Disposed));
    });

    run.drain("prepare");
    CHECK(app.kernel.services().snapshot().value().at(0).state == BindingState::Staged);
    CHECK(!candidate.ready().isReady() && !group.commit().hasValue());
    complete(prepare);
    CHECK(!candidate.ready().isReady());
    if (held) {
        run.drain("accept preparation");
        CHECK(group.snapshot().value().heldBindings == 1 && result(candidate.ready())->hasValue());
    }
    CHECK(!app.kernel.services().find<int>({"candidate"}).hasValue());
    // 先请求停止，让清理已入队，再只拒绝发布组的终态通知。
    const auto stopped = candidate.stop();
    if (held) app.scheduler->rejectNext();
    const auto aborted = group.abort();
    run.drain(held ? "stop + abort + reject notification" : "stop + abort before owner delivery");
    CHECK(aborted.hasValue() == !held);
    CHECK(!held || aborted.error().code == ErrorCode::SchedulerClosed);
    CHECK(group.snapshot().value().state == PublicationState::Aborted);
    CHECK(group.snapshot().value().deliveryBlocked == held && !group.commit().hasValue());
    CHECK(held || result(candidate.ready())->error().code == ErrorCode::OperationCancelled);
    CHECK(!stopped.isReady() && cleanups == 1 && !resource.expired());
    CHECK(operation.target.isReady() == held && !app.kernel.remount(candidate).hasValue());
    complete(cleanup);
    CHECK(!stopped.isReady() && !resource.expired());
    run.drain("complete cleanup");
    CHECK(result(stopped)->value().quiescent && result(stopped) == result(candidate.stop()));
    CHECK(result(observed)->hasValue() && receipts == 1 && cleanups == 1 && resource.expired());
    CHECK(external.snapshot().value().state == InstanceState::Pending && !external.ready().isReady());
    CHECK(starts == 0 && publications == 0 && app.kernel.lifecycleSnapshot().value().lostThrough == 0);
    CHECK(app.kernel.services().snapshot().value().empty());
    const auto closed = owner.close();
    app.finish().value();
    CHECK(result(closed)->value().quiescent);
}

/** @brief 交换旧调用与消费者清理的完成顺序，验证提供者等待两者且迟到观察不能调用新绑定。 */
void withdraw(Run& run, bool callFirst)
{
    auto& app = run.app;
    Promise<void> work, cleanup;
    std::weak_ptr<int> resource;
    int providers = 0, releases = 0, starts = 0, cleanups = 0, receipts = 0;
    const auto publisher = app.kernel.registerPlugin("publisher", [&](Context ctx) {
        auto output = std::make_shared<int>(++providers);
        resource = output;
        ctx.provide({"store"}, output).value();
        ctx.onCleanup([&](CleanupContext) {
            ++releases;
            return completedTask();
        }).value();
        return completedTask();
    }, {}, {ServiceOutput::of<int>({"store"})}).value();
    const auto provider = app.kernel.mount(publisher).value();
    std::optional<ServiceRef<int>> service;
    std::optional<CleanupContext> closing;
    std::optional<Task<CleanupReport>> nested;
    const auto reader = app.kernel.registerPlugin("reader", [&](Context ctx) {
        service.emplace(ctx.consume<int>({"store"}).value());
        if (++starts == 1) {
            ctx.onCleanup([&](CleanupContext window) {
                ++cleanups;
                closing.emplace(window);
                nested.emplace(provider.stop());
                return cleanup.task();
            }).value();
        }
        return completedTask();
    }, {ServiceRequirement::of<int>({"store"})}).value();
    const auto consumer = app.kernel.mount(reader).value();
    run.drain("publish + connect");
    CHECK(starts == 1 && service);
    const auto old = *service;
    const auto id = app.kernel.services().snapshot().value().at(0).id;
    const auto call = old.invoke([&](int&) { return work.task(); });
    const auto late = std::make_shared<testing::FakeScheduler>();
    const auto delivered = call.thenOn(late, [&](const Result<void>& outcome) {
        ++receipts;
        CHECK(outcome.hasValue() && !old.withService([](int&) {}).hasValue());
        CHECK(!closing->withService(old, [](int&) {}).hasValue());
    });
    const auto stopped = provider.stop();
    CHECK(!app.kernel.services().find<int>({"store"}).hasValue());
    CHECK(!result(old.invoke([](int&) { return completedTask(); }))->hasValue());
    run.drain("withdraw + reenter stop from cleanup");
    CHECK(cleanups == 1 && closing && nested && !nested->isReady());
    const auto retained = [&](std::size_t calls) {
        const auto binding = app.kernel.services().snapshot().value().at(0);
        CHECK(binding.id == id && binding.state == BindingState::Retiring);
        CHECK(binding.activeCalls == calls && binding.committedLeases == 1);
        CHECK(!stopped.isReady() && !resource.expired() && releases == 0);
        CHECK(!app.kernel.remount(provider).hasValue() && !old.withService([](int&) {}).hasValue());
    };
    retained(1);
    complete(callFirst ? work : cleanup);
    retained(1);
    run.drain(callFirst ? "finish call first" : "finish cleanup first");
    CHECK(call.isReady() == callFirst);
    retained(callFirst ? 0 : 1);
    int read = 0;
    CHECK(closing->withService(old, [&](int& value) { read = value; }).hasValue() == callFirst);
    CHECK(read == (callFirst ? 1 : 0));
    complete(callFirst ? cleanup : work);
    retained(callFirst ? 0 : 1);
    run.drain("finish remaining barrier");
    CHECK(result(call)->hasValue() && result(stopped)->value().quiescent);
    CHECK(result(*nested) == result(stopped) && releases == 1 && cleanups == 1 && resource.expired());
    CHECK(app.kernel.services().snapshot().value().empty() && !delivered.isReady());
    CHECK(consumer.snapshot().value().state == InstanceState::Pending);
    const auto next = app.kernel.remount(provider).value();
    run.drain("remount + resume");
    CHECK(result(next.ready())->hasValue() && starts == 2 && consumer.snapshot().value().epoch == 2);
    CHECK(app.kernel.services().snapshot().value().at(0).id != id);
    CHECK(late->runUntilIdle().value() == 1 && result(delivered)->hasValue() && receipts == 1);
    service->withService([](int& value) { CHECK(value == 2); }).value();
    app.finish().value();
    CHECK(releases == 2 && cleanups == 1 && resource.expired() && late->pending() == 0);
}
} // namespace

/** @brief 每个确定性序列使用独立内核重复执行，失败时输出轮次、注入窗口和资源轨迹。 */
int main(int argc, char** argv)
{
    const bool stress = argc == 2 && std::string(argv[1]) == "--stress";
    if (argc != 1 && !stress) return EXIT_FAILURE;
    const int rounds = stress ? 1000 : 100;
    void (*const scenarios[])(Run&) = {
        cancelParent,
        [](Run& run) { cancelOutput(run, false); },
        [](Run& run) { cancelOutput(run, true); },
        [](Run& run) { withdraw(run, true); },
        [](Run& run) { withdraw(run, false); },
    };
    for (int round = 1; round <= rounds; ++round) {
        for (std::size_t scenario = 0; scenario < std::size(scenarios); ++scenario) {
            Run run;
            try {
                scenarios[scenario](run);
            } catch (const std::exception& e) {
                std::cerr << "seed=" << scenario << " round=" << round << " workload=0 "
                          << e.what() << run.trace.str() << '\n';
                return EXIT_FAILURE;
            }
        }
    }
    std::cout << "fault_gates sequences=" << std::size(scenarios) << " rounds=" << rounds << '\n';
    return EXIT_SUCCESS;
}
