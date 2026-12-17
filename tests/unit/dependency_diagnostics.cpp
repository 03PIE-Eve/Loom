/** @file dependency_diagnostics.cpp
 * @brief 通过真实租约对照声明、隔离域、退役范围和激活失败诊断。
 */
#include <plugin_runtime/composition.hpp>
#include <plugin_runtime/testing/fixture.hpp>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace plugin_runtime;
using testing::Fixture;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

namespace {
/** @brief 合并固定和附加需求，区分同名同类型的外部注册表。 */
void declarations()
{
    Fixture app;
    const auto realm = app.kernel.services().createRealm().value();
    const auto view = RealmMap{}.isolate("store", realm).value();
    const auto local = app.publish({"store", 1, realm}, std::make_shared<int>(1), {2, {"read", "write"}}).value();
    const auto extra = app.publish({"extra"}, std::make_shared<int>(2)).value();
    ServiceRegistry other(app.scheduler);
    const auto external = other.stage({"extra"}, std::make_shared<int>(3)).value();
    external.publish().value();
    const auto runtime = app.kernel.registerPlugin("consumer", [](Context ctx) {
        ctx.consume<int>({"store"}).value();
        ctx.consume<int>({"extra"}).value();
        CHECK(ctx.consume<double>({"extra"}).error().code == ErrorCode::DependencyVersion);
        return completedTask();
    }, {ServiceRequirement::of<int>({"store"}, 1, {"read"})}).value();
    const auto owner = app.kernel.mount(runtime, {}, view, {
        ServiceRequirement::of<int>({"store", 1, realm}, 2, {"write"}), ServiceRequirement::of<int>({"extra"})
    }).value();
    app.drain().value();
    CHECK(owner.snapshot().value().state == InstanceState::Active);
    const auto requirements = owner.dependencies().value();
    CHECK(requirements.size() == 2 && requirements.back().key.realm == realm);
    CHECK(requirements.back().minimumMinor == 2 && requirements.back().capabilities.size() == 2);
    CHECK(owner.dynamicDependencies().value().empty() && owner.snapshot().value().committedLeases == 2);
    const auto ctx = owner.whenActiveAfter().tryResult()->value();
    ctx.consume<int>(other, {"extra"}).value();
    const auto actual = owner.dynamicDependencies().value();
    CHECK(actual.size() == 1 && actual[0].binding == external.snapshot().value().id && !actual[0].invalidatesOwner);
    bool rejected = false;
    std::thread worker([&] { rejected = owner.dynamicDependencies().error().code == ErrorCode::WrongThread; });
    worker.join();
    CHECK(rejected);
    external.retire().value();
    app.drain().value();
    CHECK(ctx.identity().hasValue() && external.snapshot().value().committedLeases == 1);
    const auto stopped = owner.stop();
    app.drain().value();
    CHECK(stopped.isReady() && stopped.tryResult()->value().quiescent && owner.dynamicDependencies().value().empty());
    external.release().value();
    app.withdraw(local).value();
    app.withdraw(extra).value();
    app.finish().value();
}

/** @brief 同一服务由父直接消费或由子声明观察。读取快照不改变实际边、评估批次与激活次数。 */
void retirement()
{
    Fixture app;
    const auto registry = app.kernel.services();
    const auto provider = app.publish({"feature"}, std::make_shared<int>(1)).value();
    int directStarts = 0, parentStarts = 0;
    const auto directRuntime = app.kernel.registerPlugin("direct", [&](Context ctx) {
        ++directStarts;
        for (int i = 0; i < 3; ++i) {
            const auto service = ctx.consume<int>({"feature"});
            CHECK(service.hasValue() || service.error().code == ErrorCode::DependencyMissing);
        }
        return completedTask();
    }).value();
    const auto parentRuntime = app.kernel.registerPlugin("parent", [&](Context) {
        ++parentStarts;
        return completedTask();
    }).value();
    const auto direct = app.kernel.mount(directRuntime).value();
    const auto parent = app.kernel.mount(parentRuntime).value();
    app.drain().value();
    CHECK(parent.snapshot().value().state == InstanceState::Active);
    const auto context = parent.whenActiveAfter().tryResult()->value();
    const auto child = observeService<int>(context, {"feature"}, [](auto) {}).value();
    app.drain().value();
    const auto initial = direct.snapshot().value();
    const auto childId = child.snapshot().value().instance;
    const auto binding = provider.snapshot().value().id;
    const auto evaluations = registry.dependencyEvaluationCount().value();
    const auto checkGraph = [&] {
        const auto graph = registry.dependencyGraph().value();
        CHECK(graph.instances.size() == 3 && graph.bindings.size() == 1);
        const auto& row = graph.bindings[0];
        CHECK(row.binding.id == binding && row.binding.committedLeases == 2 && row.consumers.size() == 2);
        const auto first = row.consumers[0].instance;
        const auto second = row.consumers[1].instance;
        CHECK((first == initial.instance && second == childId) || (first == childId && second == initial.instance));
        for (const auto& node : graph.instances) {
            if (node.instance == childId) {
                CHECK(node.parent == context.identity().value().instance);
                CHECK(node.dependencies.size() == 1 && node.dependencies[0].name == "feature");
            } else CHECK(node.dependencies.empty());
        }
    };
    checkGraph();
    for (int i = 0; i < 3; ++i) {
        CHECK(direct.dependencies().value().empty());
        const auto rows = direct.dynamicDependencies().value();
        CHECK(rows.size() == 1 && rows[0].binding == binding && rows[0].key.name == "feature");
        CHECK(rows[0].instance == initial.instance && rows[0].epoch == initial.epoch && rows[0].invalidatesOwner);
        CHECK(parent.dynamicDependencies().value().empty() && child.dynamicDependencies().value().empty());
    }
    checkGraph();
    CHECK(app.drain().value() == 0 && registry.dependencyEvaluationCount().value() == evaluations);
    CHECK(directStarts == 1 && parentStarts == 1);
    const auto operation = direct.update("next", initial.revision).value();
    app.drain().value();
    CHECK(operation.target.isReady() && operation.target.tryResult()->value().outcome == StableOutcome::Active);
    const auto next = direct.dynamicDependencies().value();
    CHECK(next.size() == 1 && next[0].epoch != initial.epoch && next[0].binding == binding);
    provider.retire().value();
    CHECK(direct.dynamicDependencies().value().size() == 1);
    app.withdraw(provider).value();
    CHECK(directStarts == 3 && direct.dynamicDependencies().value().empty());
    CHECK(parentStarts == 1 && context.identity().hasValue() && child.snapshot().value().state == InstanceState::Pending);
    app.finish().value();
}

/** @brief 同时解释每个未满足的契约；环沿用激活预检的逐边错误，无需再次求图。 */
void waits()
{
    Fixture app;
    const auto type = app.publish({"b"}, std::make_shared<double>(1.0)).value();
    const auto minor = app.publish({"c"}, std::make_shared<int>(1)).value();
    const auto capability = app.publish({"d"}, std::make_shared<int>(1)).value();
    const auto start = [](Context) { return completedTask(); };
    const auto runtime = app.kernel.registerPlugin("wait", start, {
        ServiceRequirement::of<int>({"a"}), ServiceRequirement::of<int>({"b"}),
        ServiceRequirement::of<int>({"c"}, 1), ServiceRequirement::of<int>({"d"}, 0, {"write"})
    }).value();
    const auto waiting = app.kernel.mount(runtime).value();
    const auto left = app.kernel.registerPlugin("left", start, {ServiceRequirement::of<int>({"right"})},
        {ServiceOutput::of<int>({"left"})}).value();
    const auto right = app.kernel.registerPlugin("right", start, {ServiceRequirement::of<int>({"left"})},
        {ServiceOutput::of<int>({"right"})}).value();
    const auto first = app.kernel.mount(left).value();
    const auto second = app.kernel.mount(right).value();
    app.drain().value();
    CHECK(waiting.snapshot().value().state == InstanceState::Pending && waiting.dynamicDependencies().value().empty());
    const auto rows = waiting.dependencies().value();
    CHECK(rows.size() == 4 && rows[0].error && rows[0].error->code == ErrorCode::DependencyMissing);
    CHECK(rows[0].error->phase == "service.missing");
    for (std::size_t i = 1; i < rows.size(); ++i)
        CHECK(rows[i].error && rows[i].error->code == ErrorCode::DependencyVersion);
    CHECK(rows[1].error->phase == "service.type" && rows[2].error->phase == "service.minor");
    CHECK(rows[3].error->phase == "service.capability");
    const auto cycle = first.snapshot().value();
    CHECK(cycle.failure && cycle.failure->code == ErrorCode::DependencyCycle && cycle.failure->causes.size() == 2);
    CHECK(cycle.failure->causes[0].instance == cycle.instance);
    CHECK(cycle.failure->causes[1].instance == second.snapshot().value().instance);
    app.withdraw(type).value();
    app.withdraw(minor).value();
    app.withdraw(capability).value();
    app.finish().value();
}
} // namespace

/** @brief 每组测试使用独立内核，退出时核对所有账目。 */
int main()
{
    try {
        declarations();
        retirement();
        waits();
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
