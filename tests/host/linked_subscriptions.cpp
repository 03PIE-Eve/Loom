/** @file linked_subscriptions.cpp
 * @brief 经同一生产入口验证双端口、带独立授权的转发服务和等待中的订阅。
 */
#include "../../src/core/instance_ownership_p.hpp"
#include "../../src/core/replacement_inspect_p.hpp"
#include "lifecycle.hpp"
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <iostream>
#include <stdexcept>

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(std::string(#expr) + " at " + std::to_string(__LINE__)); } while (false)

namespace {
using namespace plugin_runtime;
using detail::CoreReplacementAccess;
const ServiceKey data{"links.data"}, view{"links.view"}, grant{"links.grant"}, tool{"links.tool"};

/** @brief 同一受管实例承诺同时发布两个独立服务。 */
Runtime producer(int value)
{
    return Runtime([value](Context ctx) {
        if (!value) return failedTask(makeError(ErrorCode::ActivationFailed, "unavailable generation"));
        ctx.provide(data, std::make_shared<int>(value)).value();
        ctx.provide(view, std::make_shared<int>(value * 2)).value();
        return completedTask();
    }, {}, {ServiceOutput::of<int>(data), ServiceOutput::of<int>(view)});
}

/** @brief 调用真实的已提交引用。失效租约不能靠重新查找替代。 */
int read(const ServiceRef<int>& ref)
{
    int value = 0;
    ref.withService([&](int& number) { value = number; }).value();
    return value;
}

/** @brief 原地重绑只能重启连接，不能重新执行父实例或独立授权工厂。 */
void links(bool authorized, bool recover)
{
    auto scheduler = std::make_shared<testing::FakeScheduler>();
    auto kernel = std::make_shared<Kernel>(scheduler);
    const auto drain = [&] { scheduler->runUntilIdle().value(); };
    const auto provider = kernel->registerRuntime("provider", producer(1)).value();
    kernel->mount(provider).value();
    const auto allow = kernel->registerPlugin("authorization", [](Context ctx) {
        ctx.provide(grant, std::make_shared<int>(100)).value();
        return completedTask();
    }, {}, {ServiceOutput::of<int>(grant)}).value();
    if (authorized) kernel->mount(allow).value();
    int starts = 0, calls = 0, deliveries = 0;
    std::optional<Instance> panel, relay, listener;
    std::optional<ServiceRef<int>> reading, display, action;
    const auto holder = kernel->registerPlugin("holder", [&](Context root) {
        ++starts;
        panel = root.inject(Runtime([&](Context child) {
            ++calls;
            reading = child.consume<int>(data).value();
            display = child.consume<int>(view).value();
            return completedTask();
        }, {ServiceRequirement::of<int>(data), ServiceRequirement::of<int>(view)})).value();
        relay = root.inject(Runtime([](Context child) {
            const auto sum = read(child.consume<int>(data).value()) + read(child.consume<int>(grant).value());
            child.provide(tool, std::make_shared<int>(sum)).value();
            return completedTask();
        }, {ServiceRequirement::of<int>(data), ServiceRequirement::of<int>(grant)}, {ServiceOutput::of<int>(tool)})).value();
        listener = root.inject(Runtime([&](Context child) {
            ++deliveries;
            action = child.consume<int>(tool).value();
            return completedTask();
        }, {ServiceRequirement::of<int>(tool)})).value();
        return completedTask();
    }).value();
    const auto parent = kernel->mount(holder).value();
    drain();
    const auto owner = parent.snapshot().value();
    const auto first = panel->snapshot().value();
    const auto link = relay->snapshot().value();
    const auto sink = listener->snapshot().value();
    CHECK(starts == 1 && calls == 1 && read(*reading) == 1 && read(*display) == 2);
    CHECK(authorized ? action && read(*action) == 101 : !action);
    const auto previous = *display;
    const auto oldTool = action;
    const auto review = CoreReplacementAccess::reviewUpdate(*kernel, provider.id()).value();
    std::cout << "linked subscriptions authorized=" << authorized << " recovery=" << recover
              << " affected=" << review.members.size() << std::endl;
    CHECK(review.members.size() == 4 && kernel->replacementClosure({provider.id()}).value().members.size() == 5);
    auto scope = CoreReplacementAccess::reserve(*kernel, {provider.id()}, {}, true).value();
    CHECK(scope.inputs().value().size() == 1 && !panel->checkMutation().hasValue());
    auto next = producer(recover ? 0 : 2);
    scope.prepareDefinitions({{provider.id(), next}}).value();
    const auto stopped = scope.stop();
    drain();
    CHECK(stopped.isReady() && stopped.tryResult()->value().quiescent);
    CHECK(!previous.withService([](int&) {}).hasValue());
    if (oldTool) CHECK(!oldTool->withService([](int&) {}).hasValue());
    if (recover) {
        const auto failed = scope.stage(next).value();
        drain();
        CHECK(!failed.ready().tryResult()->hasValue());
        const auto discarded = scope.discard();
        drain();
        CHECK(discarded.tryResult()->value().quiescent);
    }
    const auto current = scope.stage(recover ? provider : next).value();
    drain();
    CHECK(current.ready().tryResult()->hasValue() && calls == 1 && starts == 1);
    scope.prepareCommit(recover ? ReplacementCommitMode::Recovery : ReplacementCommitMode::Candidate).value();
    scope.commitPrepared().value();
    drain();
    CHECK(!kernel->services().find<int>(tool).hasValue() && calls == 1);
    scope.release().value();
    drain();
    const int expected = recover ? 1 : 2;
    CHECK(starts == 1 && calls == 2 && read(*reading) == expected && read(*display) == 2 * expected);
    CHECK(!previous.withService([](int&) {}).hasValue());
    if (!authorized) {
        CHECK(deliveries == 0 && relay->snapshot().value().state == InstanceState::Pending);
        kernel->mount(allow).value();
        drain();
    }
    CHECK(deliveries == (authorized ? 2 : 1) && action && read(*action) == 100 + expected);
    CHECK(parent.snapshot().value().epoch == owner.epoch);
    CHECK(panel->snapshot().value().instance == first.instance && panel->snapshot().value().epoch > first.epoch);
    CHECK(relay->snapshot().value().instance == link.instance && relay->snapshot().value().epoch > link.epoch);
    CHECK(listener->snapshot().value().instance == sink.instance && listener->snapshot().value().epoch > sink.epoch);
    auto closed = kernel->close();
    drain();
    CHECK(closed.tryResult()->value().quiescent && kernel->services().snapshot().value().empty());
}

/** @brief 由提供者自己创建的可选订阅。候选构造期间禁止触发外部观察。 */
void ownedObserver(bool available, bool failure)
{
    auto scheduler = std::make_shared<testing::FakeScheduler>();
    auto kernel = std::make_shared<Kernel>(scheduler);
    auto drain = [&] { scheduler->runUntilIdle().value(); };
    int active = 0, retired = 0, value = 0;
    const auto source = kernel->registerPlugin("source", [](Context context) {
        context.provide(grant, std::make_shared<int>(7)).value();
        return completedTask();
    }, {}, {ServiceOutput::of<int>(grant)}).value();
    if (available) kernel->mount(source).value();
    const auto observer = [&](int version) {
        return Runtime([&, version](Context context) {
            context.provide(data, std::make_shared<int>(version)).value();
            if (version == 0) return completedTask();
            const auto unexpected = [&](ServiceKey key) {
                const auto result = context.inject(Runtime([](Context) { return completedTask(); },
                                                           {ServiceRequirement::of<int>(key)}));
                CHECK(!result.hasValue() && result.error().code == ErrorCode::ConfigConflict);
            };
            if (version == 2) unexpected(view);
            auto attached = context.inject(Runtime([&, version](Context child) {
                ++active;
                value = read(child.consume<int>(grant).value()) * version;
                child.onCleanup([&](CleanupContext) { ++retired; return completedTask(); }).value();
                return completedTask();
            }, {ServiceRequirement::of<int>(grant)}));
            if (version == 2) unexpected(grant);
            return attached.hasValue() ? completedTask() : failedTask(attached.error());
        }, {}, {ServiceOutput::of<int>(data)});
    };
    const auto old = kernel->registerRuntime("observer", observer(1)).value();
    kernel->mount(old).value();
    drain();
    CHECK(active == int(available));
    const auto before = kernel->services().find<int>(data).value();
    auto scope = CoreReplacementAccess::reserve(*kernel, {old.id()}, {}, true).value();
    CHECK(scope.snapshot().value().closure.members.size() == 2);
    CHECK(scope.inputs().value().size() == 1);
    const auto next = observer(failure ? 0 : 2);
    scope.prepareDefinitions({{old.id(), next}}).value();
    const auto stopped = scope.stop();
    drain();
    CHECK(stopped.isReady() && stopped.tryResult()->value().quiescent && retired == active);
    const auto candidate = scope.stage(next).value();
    drain();
    CHECK(candidate.ready().tryResult()->hasValue() && active == retired);
    using detail::InstanceOwnershipAccess;
    const auto owner = std::make_shared<const detail::InstanceOwnerIdentity>();
    CHECK(!InstanceOwnershipAccess::prepare(candidate, owner).hasValue());
    auto selected = candidate;
    if (failure) {
        CHECK(!scope.prepareCommit(ReplacementCommitMode::Candidate).hasValue());
        const auto discarded = scope.discard();
        drain();
        CHECK(discarded.tryResult()->value().quiescent);
        const auto restored = scope.stage(old).value();
        drain();
        selected = restored;
        CHECK(restored.ready().tryResult()->hasValue() && active == retired);
    }
    scope.prepareCommit(failure ? ReplacementCommitMode::Recovery : ReplacementCommitMode::Candidate).value();
    // 与配置驱动一样只接管已准备的根及其子树，不能把冻结的观察者当独立根接管。
    std::vector<Instance> members{selected};
    InstanceOwnershipAccess::expand(members);
    CHECK(members.size() == 2 && members.back().snapshot().value().state == InstanceState::Pending);
    CHECK(!InstanceOwnershipAccess::prepare(members.back(), owner).hasValue());
    auto adoption = InstanceOwnershipAccess::prepare(selected, owner);
    CHECK(adoption.hasValue() && adoption.value().ready());
    scope.commitPrepared().value();
    adoption.value().publish();
    for (const auto& member : members)
        CHECK(InstanceOwnershipAccess::owner(member).value() == owner);
    drain();
    CHECK(active == retired && !before.withService([](int&) {}).hasValue());
    scope.release().value();
    drain();
    CHECK(read(kernel->services().find<int>(data).value()) == (failure ? 1 : 2));
    if (!available) {
        CHECK(active == 0);
        kernel->mount(source).value();
        drain();
    }
    CHECK(active == retired + 1 && value == (failure ? 7 : 14));
    auto closed = kernel->close();
    drain();
    CHECK(closed.tryResult()->value().quiescent && active == retired);
}
/** @brief 仅有工具转发方、没有授权和消费者时，不得要求整个父插件参与重建。 */
void waitingRelay()
{
    auto scheduler = std::make_shared<testing::FakeScheduler>();
    auto kernel = std::make_shared<Kernel>(scheduler);
    const auto drain = [&] { scheduler->runUntilIdle().value(); };
    const auto source = kernel->registerRuntime("source", producer(1)).value();
    kernel->mount(source).value();
    std::optional<Instance> relay;
    int calls = 0;
    const auto holder = kernel->registerPlugin("holder", [&](Context parent) {
        relay = parent.inject(Runtime([&](Context context) {
            ++calls;
            const auto sum = read(context.consume<int>(data).value()) + read(context.consume<int>(grant).value());
            context.provide(tool, std::make_shared<int>(sum)).value();
            return completedTask();
        }, {ServiceRequirement::of<int>(data), ServiceRequirement::of<int>(grant)},
           {ServiceOutput::of<int>(tool)})).value();
        return completedTask();
    }).value();
    const auto owner = kernel->mount(holder).value();
    drain();
    const auto parent = owner.snapshot().value();
    const auto before = relay->snapshot().value();
    CHECK(before.state == InstanceState::Pending && calls == 0);
    auto scope = CoreReplacementAccess::reserve(*kernel, {source.id()}, {}, true).value();
    CHECK(scope.snapshot().value().closure.members.size() == 2 && scope.inputs().value().size() == 1);
    const auto next = producer(2);
    scope.prepareDefinitions({{source.id(), next}}).value();
    const auto stopped = scope.stop();
    drain();
    CHECK(stopped.tryResult()->value().quiescent);
    const auto current = scope.stage(next).value();
    drain();
    CHECK(current.ready().tryResult()->hasValue());
    scope.prepareCommit(ReplacementCommitMode::Candidate).value();
    scope.commitPrepared().value();
    scope.release().value();
    drain();
    CHECK(!calls && relay->snapshot().value().state == InstanceState::Pending);
    const auto authority = kernel->registerPlugin("grant", [](Context context) {
        context.provide(grant, std::make_shared<int>(10)).value();
        return completedTask();
    }, {}, {ServiceOutput::of<int>(grant)}).value();
    kernel->mount(authority).value();
    drain();
    CHECK(calls == 1 && read(kernel->services().find<int>(tool).value()) == 12);
    CHECK(relay->snapshot().value().instance == before.instance && owner.snapshot().value().epoch == parent.epoch);
    const auto closed = kernel->close();
    drain();
    CHECK(closed.tryResult()->value().quiescent);
}

} // namespace

/** @brief 同时覆盖已连接和未授权两种实际工作区。 */
int main()
{
    try {
        waitingRelay();
        for (bool connected : {true, false})
            for (bool recovery : {false, true}) {
                links(connected, recovery);
                ownedObserver(connected, recovery);
            }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << std::endl;
        return 1;
    }
}
