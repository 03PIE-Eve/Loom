/** @file subscription.cpp
 * @brief 审阅换版时保留独立动态订阅者，覆盖撤销、隔离、重绑、回退及整树边界。
 */
#include "../../src/core/replacement_inspect_p.hpp"
#include "lifecycle.hpp"
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <iostream>
#include <optional>
#include <stdexcept>

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(std::string(#expr) + " at " + std::to_string(__LINE__)); } while (false)

namespace {
using namespace plugin_runtime;
using detail::CoreReplacementAccess;
const ServiceKey key{"test.subscription.value"};

/** @brief 构造一个只发布版本号的提供者，失败候选在发布前拒绝激活。 */
Runtime provider(int version, bool required = true)
{
    return Runtime([version](Context context) {
        if (!version) return failedTask(makeError(ErrorCode::ActivationFailed, "candidate rejected"));
        const auto result = context.provide(key, std::make_shared<int>(version));
        return result.hasValue() ? completedTask() : failedTask(result.error());
    }, {}, {ServiceOutput::of<int>(key, required)});
}

/** @brief 父实例拥有连接与一条缺少依赖的旁支。只有连接的末端消费被替换的服务。 */
struct Scene {
    std::shared_ptr<testing::FakeScheduler> scheduler = std::make_shared<testing::FakeScheduler>();
    std::shared_ptr<Kernel> kernel = std::make_shared<Kernel>(scheduler);
    /** @brief 可选提供者用于核对不保证新代发布输出时的保守边界。 */
    explicit Scene(bool required = true) : source(kernel->registerRuntime("source", provider(1, required)).value()) {}
    Runtime source;
    Instance provided = kernel->mount(source).value();
    std::optional<Instance> leaf, sibling;
    std::optional<ServiceRef<int>> lease;
    int owners = 0, bindings = 0, cleanups = 0;
    Promise<void> cleanup;

    /** @brief 只存储激活时捕获的租约。换代后不得通过全局查找掩盖旧租约。 */
    Task<void> bind(Context context)
    {
        ++bindings;
        lease = context.consume<int>(key).value();
        context.onCleanup([this](CleanupContext) {
            ++cleanups;
            return cleanup.task();
        }).value();
        return completedTask();
    }

    /** @brief 刷新真实的内核调度队列，不推进任何外部时钟。 */
    void drain() const { scheduler->runUntilIdle().value(); }

    /** @brief 初始化受控父树，保留根实例以便换代后复查。 */
    Instance mount(const Runtime& subscription, bool alsoBindParent = false)
    {
        std::vector<ServiceRequirement> dependencies;
        if (alsoBindParent) dependencies.push_back(ServiceRequirement::of<int>(key));
        Runtime holder([this, subscription, alsoBindParent](Context parent) {
            if (alsoBindParent) parent.consume<int>(key).value();
            leaf = parent.inject(subscription).value();
            return completedTask();
        }, dependencies);
        auto runtime = kernel->registerPlugin("owner", [this, holder](Context parent) {
            ++owners;
            parent.inject(holder).value();
            sibling = parent.inject(Runtime([](Context) { return completedTask(); },
                {ServiceRequirement::of<int>({"test.subscription.missing"})})).value();
            return completedTask();
        }).value();
        auto owner = kernel->mount(runtime).value();
        drain();
        CHECK(owners == 1 && leaf && sibling && bindings == 1 && lease);
        CHECK(sibling->snapshot().value().state == InstanceState::Pending);
        return owner;
    }

    /** @brief 从真实宿主入口读取忙闲提示和影响范围。 */
    host::OperationPreview preview() const
    {
        host::PluginSnapshot installed;
        installed.moduleId = "test.source";
        installed.runtime = source.id();
        host::LifecycleService service(kernel, scheduler, [installed](const std::string&) {
            return Result<host::PluginSnapshot>::success(installed);
        }, [] { return host::LifecycleService::Clock::time_point{}; });
        host::LifecycleRequest request{host::Action::Update, installed.moduleId, std::string(64, 'b')};
        request.mode = host::ApplyMode::WhenIdle;
        return service.preview(request).value();
    }

    /** @brief 关闭时也须能够撤销第二代的订阅。 */
    void close()
    {
        cleanup.resolve();
        const auto done = kernel->close();
        drain();
        CHECK(done.isReady() && done.tryResult()->value().quiescent);
        CHECK(kernel->services().snapshot().value().empty());
    }
};

/** @brief 旧激活先清理，候选提交或恢复发布后才允许在原实例上建立新绑定。 */
void exercise(bool recovery)
{
    Scene s;
    const auto parent = s.mount(Runtime([&](Context ctx) { return s.bind(ctx); }, {ServiceRequirement::of<int>(key)}));
    const auto owner = parent.snapshot().value();
    const auto sibling = s.sibling->snapshot().value();
    const auto leaf = s.leaf->snapshot().value();
    const auto old = *s.lease;
    CHECK(s.kernel->replacementClosure({s.source.id()}).value().members.size() == 5);
    const auto preview = s.preview();
    CHECK(preview.affected.size() == 2 && preview.affected.front().instance == leaf.instance && !preview.waiting);
    Promise<void> gate;
    const auto call = old.invoke([&](int&) { return gate.task(); });
    CHECK(s.preview().waiting);
    gate.resolve();
    s.drain();
    CHECK(call.tryResult()->hasValue());
    const auto reserve = [&] { return CoreReplacementAccess::reserve(*s.kernel, {s.source.id()}, {}, true).value(); };
    auto cancelled = reserve();
    CHECK(cancelled.snapshot().value().closure.members == preview.affected);
    CHECK(!s.leaf->checkMutation().hasValue() && !s.kernel->reserveReplacement({s.source.id()}).hasValue());
    cancelled.release().value();
    s.drain();
    CHECK(s.bindings == 1 && !s.cleanups && s.leaf->checkMutation().hasValue());

    auto scope = reserve();
    CHECK(scope.inputs().value().size() == 1);
    const auto next = provider(recovery ? 0 : 2);
    scope.prepareDefinitions({{s.source.id(), next}}).value();
    const auto stopped = scope.stop();
    s.drain();
    CHECK(s.cleanups == 1 && !stopped.isReady() && s.provided.snapshot().value().state == InstanceState::Active);
    CHECK(!old.withService([](int&) {}).hasValue());
    s.cleanup.resolve();
    s.drain();
    CHECK(stopped.tryResult()->value().quiescent);
    if (recovery) {
        const auto broken = scope.stage(next).value();
        s.drain();
        CHECK(!broken.ready().tryResult()->hasValue());
        const auto discarded = scope.discard();
        s.drain();
        CHECK(discarded.tryResult()->value().quiescent);
    }
    const auto staged = scope.stage(recovery ? s.source : next).value();
    s.drain();
    CHECK(staged.ready().tryResult()->hasValue() && s.bindings == 1);
    scope.prepareCommit(recovery ? ReplacementCommitMode::Recovery : ReplacementCommitMode::Candidate).value();
    scope.commitPrepared().value();
    s.drain();
    CHECK(s.bindings == 1 && !s.kernel->services().find<int>(key).hasValue());
    scope.release().value();
    s.drain();
    CHECK(s.bindings == 2 && s.owners == 1 && s.cleanups == 1);
    CHECK(parent.snapshot().value().epoch == owner.epoch && parent.snapshot().value().instance == owner.instance);
    CHECK(s.sibling->snapshot().value().instance == sibling.instance && s.sibling->snapshot().value().epoch == sibling.epoch);
    CHECK(s.leaf->snapshot().value().instance == leaf.instance && s.leaf->snapshot().value().epoch > leaf.epoch);
    CHECK(!old.withService([](int&) {}).hasValue());
    int actual = 0;
    s.lease->withService([&](int& version) { actual = version; }).value();
    CHECK(actual == (recovery ? 1 : 2));
    s.close();
    CHECK(s.cleanups == 2);
}

/** @brief 需要完整重建的几类消费者和提供者。 */
enum class Guard { Output, Registered, Stateful, Optional, Parent, Additional };

/** @brief 仅有一个无状态、无输出的动态订阅者可以免于整树重建。 */
void requireOwner(Guard guard)
{
    Scene s(guard != Guard::Optional);
    const ServiceKey other{"test.subscription.other"};
    const std::vector<ServiceRequirement> requirements{ServiceRequirement::of<int>(key)};
    const auto activate = [&](Context context) {
        if (guard == Guard::Output) context.provide(other, std::make_shared<int>(2)).value();
        if (guard == Guard::Stateful)
            context.state({[] { return Result<std::string>::success("{}"); },
                           [](std::string_view) { return Result<void>::success(); }}).value();
        return s.bind(context);
    };
    Runtime child(activate, requirements);
    if (guard == Guard::Output)
        child = Runtime(activate, requirements, {ServiceOutput::of<int>(other)});
    if (guard == Guard::Registered)
        child = s.kernel->registerRuntime("registered", child).value();
    if (guard == Guard::Stateful)
        child = Runtime::stateful(activate, {{"subscription", 1}, [](const StateSnapshot& value) {
            return Result<std::string>::success(value.json);
        }}, requirements);
    s.mount(child, guard == Guard::Parent);
    if (guard == Guard::Additional) {
        const auto extra = s.kernel->registerPlugin("extra", [other](Context context) {
            context.provide(other, std::make_shared<int>(2)).value();
            return completedTask();
        }, {}, {ServiceOutput::of<int>(other)}).value();
        s.kernel->mount(extra).value();
        s.drain();
        CHECK(s.preview().affected.size() == 2);
        const auto context = s.leaf->whenActiveAfter().tryResult()->value();
        auto stale = CoreReplacementAccess::reserve(*s.kernel, {s.source.id()}, {}, true).value();
        context.consume<int>(other).value();
        const auto frozen = stale.freeze();
        CHECK(!frozen.hasValue() && frozen.error().code == ErrorCode::ConfigConflict);
        stale.release().value();
    }
    const auto complete = s.kernel->replacementClosure({s.source.id()}).value().members;
    CHECK(complete.size() == 5 && s.preview().affected == complete);
    auto scope = CoreReplacementAccess::reserve(*s.kernel, {s.source.id()}, {}, true).value();
    CHECK(scope.inputs().value().size() == complete.size());
    scope.release().value();
    s.close();
}
} // namespace

/** @brief 逐一执行真实候选、恢复和拒绝优化的对照。 */
int main()
{
    try {
        exercise(false);
        exercise(true);
        for (const auto guard : {Guard::Output, Guard::Registered, Guard::Stateful,
                                 Guard::Optional, Guard::Parent, Guard::Additional})
            requireOwner(guard);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << std::endl;
        return 1;
    }
}
