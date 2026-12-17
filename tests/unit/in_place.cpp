/** @file in_place.cpp
 * @brief 用真实实例、子代租约、在途调用和换版占用核对原位更新的提交边界。
 */
#include <plugin_runtime/testing/fixture.hpp>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace plugin_runtime;
using testing::Fixture;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(std::string(#expr) + " at " + std::to_string(__LINE__)); } while (false)

namespace {
using Cell = ConfigCell<std::string>;

/** @brief 只在准备阶段注入竞争操作。用独立字符串模拟插件业务值。 */
struct Probe {
    int starts = 0;
    int preparations = 0;
    std::function<void()> interrupt;

    /** @brief 要求先前生效的配置与业务值匹配，拒绝时不返回候选。 */
    Result<Cell> bind(const Context& context)
    {
        return context.bindConfig<std::string>(context.config(),
            [this](const std::string& value, const std::string& previous, const std::string& next) {
                ++preparations;
                if (value != previous || next.empty())
                    return Result<std::string>::failure(makeError(ErrorCode::ConfigInvalid, "invalid candidate"));
                if (auto action = std::exchange(interrupt, {})) action();
                return Result<std::string>::success(next);
            });
    }

    /** @brief 每代只登记一份运行值，并以托管服务提供真实调用入口。 */
    Runtime install(Fixture& app)
    {
        return app.kernel.registerPlugin("reader", [this](Context context) {
            ++starts;
            auto cell = bind(context).value();
            CHECK(!bind(context).hasValue());
            context.provide({"reader"}, std::make_shared<Cell>(std::move(cell))).value();
            return completedTask();
        }, {}, {ServiceOutput::of<Cell>({"reader"})}).value();
    }
};

/** @brief 读取一份已完成的回执，避免借用临时任务中的结果。 */
template<class T> T settled(const Task<T>& task)
{
    auto result = task.tryResult();
    CHECK(result && result->hasValue());
    return result->value();
}

/** @brief 同一个代次内，旧业务调用、旧上下文和旧操作回执分别保留原始值。 */
void continuity()
{
    Probe probe;
    Fixture app;
    const auto runtime = probe.install(app);
    const auto instance = app.kernel.mount(runtime, "one").value();
    const auto first = instance.operation().value();
    CHECK(!instance.supportsInPlace().value() && !instance.updateInPlace("early", 1).hasValue());
    app.drain().value();
    CHECK(instance.supportsInPlace().value());
    CHECK(instance.updateInPlace("one", 1).value().id == first.id && probe.preparations == 0);
    const auto original = settled(instance.whenActiveAfter());
    const auto activated = instance.awaitActive(1);
    const auto nextEpoch = instance.whenActiveAfter(1);
    const auto child = original.inject(Runtime([](Context) { return completedTask(); },
                                               {ServiceRequirement::of<Cell>({"reader"})})).value();
    app.drain().value();
    const auto childBefore = child.operation().value();
    const auto service = settled(child.whenActiveAfter()).consume<Cell>({"reader"}).value();
    Promise<void> gate;
    std::string completed;
    const auto pending = service.invoke([&](Cell& cell) {
        return gate.task().thenOn(app.scheduler, [&, pinned = cell.read()](const Result<void>&) {
            CHECK(pinned);
            completed = *pinned;
        });
    });
    app.drain().value();
    const auto before = app.kernel.services().snapshot().value().at(0);
    CHECK(before.committedLeases == 1 && before.activeCalls == 1 && !pending.isReady());
    EffectScope owner(app.scheduler);
    std::vector<LifecycleEvent> events;
    app.kernel.observeLifecycle(owner, [&](const LifecycleBatch& batch) {
        events.insert(events.end(), batch.events.begin(), batch.events.end());
    }).value();

    const auto second = instance.updateInPlace("two", 1).value();
    CHECK(second.target.isReady() && second.revision == 2 && second.id != first.id);
    const auto current = settled(instance.whenActiveAfter());
    CHECK(original.config() == "one" && current.config() == "two");
    CHECK(original.runningConfig().value().revision == 2 && original.runningConfig().value().config == "two");
    const auto realm = app.kernel.services().createRealm().value();
    const auto derived = original.isolate("private", realm).value();
    std::optional<CleanupSnapshot> oldCleanup, newerCleanup;
    derived.onCleanup([&](CleanupContext cleanup) {
        oldCleanup = cleanup.snapshot().value();
        return completedTask();
    }).value();
    const auto third = instance.updateInPlace("three", 2).value();
    current.onCleanup([&](CleanupContext cleanup) {
        newerCleanup = cleanup.snapshot().value();
        return completedTask();
    }).value();
    CHECK(current.config() == "two" && current.runningConfig().value().config == "three");
    CHECK(derived.config() == "one" && derived.runningConfig().value().revision == 3);
    CHECK(third.id != second.id && third.instance == first.instance && third.revision == 3);
    CHECK(!instance.updateInPlace("loser", 2).hasValue() && events.empty());
    app.drain().value();

    CHECK(events.size() == 2 && events[0].operation == second.id && events[1].operation == third.id);
    for (const auto& event : events)
        CHECK(event.kind == LifecycleKind::ConfigApplied && event.instance == first.instance && event.epoch == 1);
    for (const auto& op : {first, second, third}) {
        const auto stable = settled(instance.awaitTarget(op));
        CHECK(stable.outcome == StableOutcome::Active && stable.epoch == 1 && stable.revision == op.revision);
    }
    CHECK(settled(activated).revision == 1 && !nextEpoch.isReady());
    const auto tree = app.kernel.snapshot(KernelView::Tree).value();
    CHECK(tree.instances.size() == 2 && tree.instances.at(0).instance == first.instance);
    CHECK(tree.instances.at(0).epoch == 1 && tree.instances.at(0).revision == 3 && tree.instances.at(0).children == 1);
    CHECK(tree.instances.at(1).instance == childBefore.instance && tree.instances.at(1).epoch == 1);
    CHECK(child.operation().value().id == childBefore.id && child.snapshot().value().committedLeases == 1);
    const auto after = app.kernel.services().snapshot().value().at(0);
    CHECK(after.id == before.id && after.committedLeases == 1 && after.activeCalls == 1);
    std::shared_ptr<std::string> latest;
    service.withService([&](Cell& cell) { latest = cell.read(); }).value();
    CHECK(latest && *latest == "three" && probe.preparations == 2 && probe.starts == 1);
    gate.resolve();
    app.drain().value();
    CHECK(pending.isReady() && pending.tryResult()->hasValue() && completed == "one");
    const auto unsubscribed = owner.close();
    const auto stopped = instance.stop();
    app.drain().value();
    CHECK(settled(unsubscribed).quiescent && settled(stopped).quiescent);
    CHECK(oldCleanup && oldCleanup->revision == 1 && oldCleanup->config == "one");
    CHECK(newerCleanup && newerCleanup->revision == 2 && newerCleanup->config == "two");
    CHECK(!original.runningConfig().hasValue());
    const auto remounted = app.kernel.remount(instance).value();
    app.drain().value();
    CHECK(remounted.operation().value().instance != first.instance && probe.starts == 2);
    CHECK(settled(remounted.whenActiveAfter()).config() == "three");
    app.finish().value();
}

/** @brief 准备失败、旧修订、跨线程和重入写入不得给存活实例留下半份配置。 */
void rejection()
{
    Probe probe;
    Fixture app;
    const auto runtime = probe.install(app);
    const auto instance = app.kernel.mount(runtime, "initial").value();
    app.drain().value();
    const auto first = instance.operation().value();
    const auto context = settled(instance.whenActiveAfter());
    const auto reader = app.kernel.services().find<Cell>({"reader"}).value();
    std::optional<Cell> captured;
    reader.withService([&](Cell& cell) { captured.emplace(cell); }).value();
    CHECK(captured);
    const auto pinned = captured->read();
    CHECK(pinned && *pinned == "initial");
    CHECK(!probe.bind(context).hasValue());
    bool refused = false;
    std::thread other([&] {
        const auto write = instance.updateInPlace("foreign", 1);
        const auto read = context.runningConfig();
        refused = !write.hasValue() && write.error().code == ErrorCode::WrongThread &&
                  !read.hasValue() && read.error().code == ErrorCode::WrongThread && !captured->read();
    });
    other.join();
    CHECK(refused && instance.updateInPlace("stale", 0).error().code == ErrorCode::ConfigConflict);
    CHECK(probe.preparations == 0);
    CHECK(instance.updateInPlace("", 1).error().code == ErrorCode::ConfigInvalid);
    probe.interrupt = [] { throw std::runtime_error("preparation failed"); };
    CHECK(instance.updateInPlace("throws", 1).error().code == ErrorCode::CallbackFailed);
    std::optional<ReplacementScope> claim;
    probe.interrupt = [&] { claim.emplace(app.kernel.reserveReplacement({runtime.id()}).value()); };
    CHECK(!instance.updateInPlace("contended", 1).hasValue() && claim);
    CHECK(!instance.updateInPlace("reserved", 1).hasValue());
    claim->freeze().value();
    CHECK(!captured->read() && !context.runningConfig().hasValue());
    claim->release().value();
    app.drain().value();
    CHECK(probe.preparations == 3 && instance.operation().value().id == first.id);
    // 换版在准备返回前已经释放，仍须作废跨过冻结窗口的候选。
    probe.interrupt = [&] {
        auto transient = app.kernel.reserveReplacement({runtime.id()}).value();
        transient.freeze().value();
        transient.release().value();
    };
    const auto invalidated = instance.updateInPlace("interrupted", 1);
    CHECK(!invalidated.hasValue() && invalidated.error().code == ErrorCode::ConfigConflict);
    CHECK(probe.preparations == 4 && instance.operation().value().id == first.id);
    CHECK(context.runningConfig().value().revision == 1 && context.runningConfig().value().config == "initial");
    CHECK(captured->read() == pinned && instance.snapshot().value().state == InstanceState::Active);
    std::optional<ErrorCode> nested;
    probe.interrupt = [&] { nested = instance.updateInPlace("nested", 1).error().code; };
    const auto winner = instance.updateInPlace("winner", 1).value();
    CHECK(nested == ErrorCode::ConfigConflict && probe.preparations == 5);
    CHECK(winner.revision == 2 && instance.operation().value().id == winner.id);
    CHECK(instance.updateInPlace("late", 1).error().code == ErrorCode::ConfigConflict);
    const auto current = captured->read();
    CHECK(current && *current == "winner" && *pinned == "initial" && probe.starts == 1);
    app.finish().value();
    CHECK(!captured->read());
}

/** @brief 普通换代和终结可以先于候选生效。旧修订不能覆盖已获准的新一代。 */
void preemption()
{
    Probe probe;
    Fixture app;
    const auto instance = app.kernel.mount(probe.install(app), "initial").value();
    app.drain().value();
    const auto old = settled(instance.whenActiveAfter());
    std::optional<OperationHandle> restart;
    probe.interrupt = [&] { restart.emplace(instance.update("restart", 1).value()); };
    CHECK(!instance.updateInPlace("loser", 1).hasValue() && restart);
    app.drain().value();
    CHECK(settled(restart->target).epoch == 2 && restart->revision == 2 && probe.starts == 2);
    CHECK(!old.runningConfig().hasValue() && settled(instance.whenActiveAfter()).config() == "restart");
    std::optional<Task<CleanupReport>> stopping;
    probe.interrupt = [&] { stopping.emplace(instance.stop()); };
    CHECK(!instance.updateInPlace("discarded", 2).hasValue() && stopping);
    app.drain().value();
    CHECK(settled(*stopping).quiescent && instance.snapshot().value().revision == 2);
    const auto restored = app.kernel.remount(instance).value();
    app.drain().value();
    CHECK(settled(restored.whenActiveAfter()).config() == "restart");
    CHECK(probe.preparations == 2 && probe.starts == 3);
    app.finish().value();
}

/** @brief 准备期间依赖失效，即使重新取得服务，也只能启用原先已接受的值。 */
void dependencyLoss()
{
    Probe probe;
    Fixture app;
    const auto input = app.publish({"required"}, std::make_shared<int>(1)).value();
    const auto runtime = app.kernel.registerPlugin("consumer", [&](Context context) {
        probe.bind(context).value();
        return completedTask();
    }, {ServiceRequirement::of<int>({"required"})}).value();
    const auto instance = app.kernel.mount(runtime, "before").value();
    app.drain().value();
    const auto original = settled(instance.whenActiveAfter());
    bool deferred = false;
    probe.interrupt = [&] {
        input.retire().value();
        app.drain().value();
        // 准备回调退出前不能完成退役。将结果带到回调之外，防止断言异常被当作预期的准备失败。
        deferred = !instance.operation().value().target.isReady();
    };
    const auto rejected = instance.updateInPlace("uncommitted", 1);
    CHECK(deferred && probe.preparations == 1 && !rejected.hasValue());
    CHECK(!original.runningConfig().hasValue());
    app.drain().value();
    input.release().value();
    CHECK(instance.snapshot().value().revision == 1 && instance.snapshot().value().state == InstanceState::Pending);
    CHECK(settled(instance.operation().value().target).outcome == StableOutcome::PendingMissingDependency);
    const auto restored = app.publish({"required"}, std::make_shared<int>(2)).value();
    app.drain().value();
    CHECK(settled(instance.whenActiveAfter()).config() == "before" && instance.snapshot().value().epoch == 2);
    app.withdraw(restored).value();
    app.finish().value();
}

/** @brief 拒绝空回调，激活失败的同代 Context 不得把失败配置当作生效值。 */
void failedActivation()
{
    Fixture app;
    std::optional<Context> saved;
    const auto runtime = app.kernel.registerPlugin("fails", [&](Context context) {
        if (saved) return completedTask();
        const auto empty = context.bindConfig<int>(1, {});
        if (!empty.hasValue() && empty.error().code == ErrorCode::InvalidArgument)
            saved.emplace(context);
        return failedTask(makeError(ErrorCode::ActivationFailed, "rejected"));
    }).value();
    const auto instance = app.kernel.mount(runtime, "rejected").value();
    app.drain().value();
    CHECK(instance.snapshot().value().state == InstanceState::Failed && saved);
    CHECK(saved->config() == "rejected" && !saved->runningConfig().hasValue());
    const auto retry = instance.retry().value();
    app.drain().value();
    CHECK(settled(retry.target).outcome == StableOutcome::Active && !saved->runningConfig().hasValue());
    app.finish().value();
}

/** @brief 未声明能力的插件只接受原有换代路径。 */
void ordinary()
{
    Fixture app;
    const auto runtime = app.kernel.registerPlugin("default", [](Context) { return completedTask(); }).value();
    const auto instance = app.kernel.mount(runtime, "old").value();
    app.drain().value();
    CHECK(!instance.supportsInPlace().value() && !instance.updateInPlace("new", 1).hasValue());
    CHECK(instance.snapshot().value().revision == 1 && settled(instance.whenActiveAfter()).config() == "old");
    const auto restarted = instance.update("new", 1).value();
    app.drain().value();
    CHECK(settled(restarted.target).epoch == 2 && settled(instance.whenActiveAfter()).config() == "new");
    app.finish().value();
}
} // namespace

/** @brief 每个场景独立清理，任一断言失败都以非零状态退出。 */
int main()
{
    try {
        continuity();
        rejection();
        preemption();
        dependencyLoss();
        failedActivation();
        ordinary();
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
