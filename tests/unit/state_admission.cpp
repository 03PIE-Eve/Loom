/** @file state_admission.cpp
 * @brief 在真实 Scope/父子实例上验证按 key 导入、绕过拒绝与阶段回执。
 */
#include "../../src/core/instance_state_p.hpp"
#include "../../src/core/replacement_inspect_p.hpp"
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <iostream>
#include <thread>
#include <utility>
using namespace plugin_runtime;
using namespace plugin_runtime::detail;
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x))                                                                                                      \
            throw std::runtime_error(std::string(#x) + " at " + std::to_string(__LINE__));                             \
    } while (false)
namespace {
bool digits(std::string_view text) noexcept
{
    return !text.empty() && text.find_first_not_of("0123456789") == std::string_view::npos;
}
struct Data {
    std::string value = "0", observed;
};
using Values = std::vector<std::shared_ptr<Data>>;
Runtime counter(Values& values, std::uint32_t version, bool plain = false, std::optional<Runtime> child = {},
                bool bad = false)
{
    Runtime::Activate activate = [&values, plain, child](Context context) {
        auto data = std::make_shared<Data>();
        values.push_back(data);
        if (!plain) {
            auto bound = context.state({[data] { return Result<std::string>::success(data->value); },
                                        [data](std::string_view json) {
                                            data->value = json;
                                            return Result<void>::success();
                                        }});
            if (!bound.hasValue())
                return failedTask(bound.error());
        }
        data->observed = data->value;
        if (child) {
            auto created = context.inject(*child);
            return created.hasValue() ? created.value().ready() : failedTask(created.error());
        }
        return completedTask();
    };
    if (plain)
        return Runtime(std::move(activate));
    return Runtime::stateful(std::move(activate), {{"counter", version}, [bad](const StateSnapshot& source) {
                                                       return Result<std::string>::success(bad ? "bad" : source.json);
                                                   }});
}
/** @brief 从真实源实例冻结输入并在同一任务内构造或恢复候选。 */
struct Scene {
    std::shared_ptr<testing::FakeScheduler> scheduler = std::make_shared<testing::FakeScheduler>();
    Kernel kernel{scheduler};
    Values roots, children;
    std::shared_ptr<StateBudget> budget;
    std::shared_ptr<const OwnedStateSnapshot> rootState, childState;
    Runtime child, next, old;
    const bool hasChild;
    Scene(bool withChild = false, bool plain = false, bool bad = false, std::size_t limit = maxReplacementStateBytes)
        : budget(StateBudget::create(limit)), child(counter(children, 1, plain)),
          next(counter(roots, 2, plain, {}, bad)),
          old(kernel
                  .registerRuntime("old",
                                   counter(roots, 1, plain, withChild ? std::optional<Runtime>(child) : std::nullopt))
                  .value()),
          hasChild(withChild)
    {
        auto mounted = kernel.mount(old, {}, {}, {}, WorkloadId(5)).value();
        run();
        CHECK(mounted.ready().tryResult()->hasValue());
        roots.front()->value = "31";
        if (hasChild)
            children.front()->value = "71";
    }
    void run() { scheduler->runUntilIdle(30000).value(); }
    ReplacementScope stopped()
    {
        auto scope = kernel.reserveReplacement({old.id()}).value();
        scope.prepareDefinitions({{old.id(), next}}).value();
        auto original = CoreReplacementAccess::original(scope, kernel).value();
        scope.freeze().value();
        for (const auto& member : original.members) {
            auto captured = InstanceStateAccess::capture(scope, member.instance).value();
            if (!captured)
                continue;
            auto owned = ownStateSnapshot(std::move(*captured), budget, digits).value();
            if (member.input.parent.valid())
                childState = std::move(owned);
            else
                rootState = std::move(owned);
        }
        auto stopped = scope.stop();
        run();
        CHECK(stopped.tryResult()->value().quiescent);
        return scope;
    }
    /** @brief 根按原任务构造，子项从实际导入的父代继承。 */
    std::vector<StateConstruction> members() const
    {
        std::vector<StateConstruction> result{{10, {}, rootState, WorkloadId(5)}};
        if (hasChild)
            result.push_back({20, 10, childState});
        return result;
    }
    void install(ReplacementScope& scope, bool required = true)
    {
        CoreReplacementAccess::statePlan(scope, kernel, members(), budget, required).value();
    }
    /** @brief 完整激活前没有导入回执，任务身份在登记时已经确定。 */
    Instance root(const ReplacementBuilder& builder)
    {
        auto instance = builder.stageMember(10, next).value();
        CHECK(!InstanceStateAccess::receipt(instance).hasValue() && instance.snapshot().value().workload == WorkloadId(5));
        run();
        CHECK(instance.ready().tryResult()->hasValue());
        return instance;
    }
    Context context(const Instance& instance)
    {
        auto ready = instance.whenActiveAfter().tryResult();
        CHECK(ready && ready->hasValue());
        return ready->value();
    }
    void discard(ReplacementScope& scope)
    {
        auto discarded = scope.discard();
        run();
        CHECK(discarded.tryResult()->value().quiescent);
    }
    void finish(ReplacementScope& scope, bool committed = false)
    {
        if (!committed)
            discard(scope);
        scope.release().value();
        rootState.reset();
        childState.reset();
        CHECK(budget->used() == 0);
        auto closed = kernel.close();
        run();
        CHECK(closed.tryResult()->value().quiescent);
        scheduler->close();
    }
};
/** @brief 从 A 导入根和子实例，用同一发布组提交 B，返回已生效的两级成员。 */
std::pair<Instance, Instance> commitSubtree(Scene& s, ReplacementScope& scope)
{
    auto builder = CoreReplacementAccess::builder(scope, s.kernel).value();
    s.install(scope);
    auto root = s.root(builder);
    auto child = builder.injectMember(20, s.context(root), s.child).value();
    s.run();
    CHECK(child.ready().tryResult()->hasValue());
    CHECK(s.roots.back()->observed == "31" && s.children.back()->observed == "71");
    const auto proof = InstanceStateAccess::receipt(root).value();
    CHECK(proof.key == 10 && proof.epoch == 1 && proof.operation == scope.snapshot().value().operation &&
          InstanceStateAccess::receipt(child).value().key == 20);
    s.rootState.reset();
    s.childState.reset();
    CHECK(s.budget->used() == 4);
    scope.prepareCommit().value();
    scope.commitPrepared().value();
    scope.release().value();
    CHECK(s.budget->used() == 0);
    CHECK(!InstanceStateAccess::receipt(root).hasValue() && proof.key == 10);
    return {root, child};
}
/** @brief 发布后普通注入不再继承此次操作的状态。 */
void roundtrip()
{
    Scene s(true);
    auto scope = s.stopped();
    auto root = commitSubtree(s, scope).first;
    auto ordinary = s.context(root).inject(s.child).value();
    s.run();
    CHECK(ordinary.ready().tryResult()->hasValue() && s.children.back()->observed == "0");
    s.finish(scope, true);
}
/** @brief B 有新写入后，C 的动态子代越界激活失败。用原快照和新许可恢复整个 B。 */
void subtreeRecovery()
{
    Scene s(true);
    auto first = s.stopped();
    const auto [root, child] = commitSubtree(s, first);
    const auto oldRoot = s.context(root), oldChild = s.context(child);
    s.roots.back()->value = "32";
    s.children.back()->value = "72";
    s.old = s.next;
    s.next = counter(s.roots, 3);
    auto scope = s.stopped();
    CHECK(!oldRoot.source().hasValue() && !oldChild.source().hasValue());
    auto candidate = CoreReplacementAccess::builder(scope, s.kernel).value();
    s.install(scope);
    const auto pending = s.context(s.root(candidate));
    // C 的子代导入成功后尝试注入计划之外的孙代，真实准入检查应拒绝。
    const auto invalid = counter(s.children, 2, false, s.child);
    const auto failed = candidate.injectMember(20, pending, invalid).value();
    s.run();
    const auto result = failed.ready().tryResult();
    CHECK(result && !result->hasValue() && result->error().code == ErrorCode::InvalidArgument);
    CHECK(s.roots.size() == 3 && s.children.size() == 3);
    CHECK(s.roots.back()->observed == "32" && s.children.back()->observed == "72");
    CHECK(!InstanceStateAccess::receipt(failed).hasValue() && !scope.prepareCommit().hasValue());
    s.roots.back()->value = "900";
    s.children.back()->value = "901";
    s.discard(scope);
    CHECK(!pending.source().hasValue() && s.budget->used() == 4);

    const auto recovery = CoreReplacementAccess::builder(scope, s.kernel).value();
    s.install(scope);
    CHECK(!candidate.stageMember(10, s.old).hasValue());
    const auto restored = recovery.stageMember(10, s.old).value();
    s.run();
    CHECK(!candidate.injectMember(20, s.context(restored), s.child).hasValue());
    const auto rebuilt = recovery.injectMember(20, s.context(restored), s.child).value();
    s.run();
    CHECK(rebuilt.ready().isReady() && rebuilt.ready().tryResult()->hasValue());
    CHECK(s.roots.size() == 4 && s.children.size() == 4);
    CHECK(s.roots.back()->observed == "32" && s.children.back()->observed == "72");
    CHECK(rebuilt.snapshot().value().parent == restored.snapshot().value().instance);
    scope.prepareCommit(ReplacementCommitMode::Recovery).value();
    scope.commitPrepared().value();
    scope.release().value();
    CHECK(s.context(restored).source().value().instance != root.snapshot().value().instance);
    CHECK(s.context(rebuilt).source().value().instance != child.snapshot().value().instance);
    CHECK(!oldChild.source().hasValue() && !pending.source().hasValue());
    s.finish(scope, true);
}
void guards(const std::string& name)
{
    Scene s(name == "unkeyed_child" || name == "omitted" || name == "wrong_parent");
    auto scope = s.stopped();
    auto builder = CoreReplacementAccess::builder(scope, s.kernel).value();
    if (name == "wrong_parent") {
        auto members = s.members();
        members.push_back({11, {}, {}});
        CoreReplacementAccess::statePlan(scope, s.kernel, std::move(members), s.budget, true).value();
    } else
        s.install(scope);
    CHECK(!builder.stageMember(999, s.next).hasValue());
    if (name == "unkeyed_root") {
        CHECK(!builder.stage(s.next).hasValue() && s.roots.size() == 1);
    } else if (name == "wrong_thread") {
        bool rejected = false;
        std::thread worker([&] {
            auto result = builder.stageMember(10, s.next);
            rejected = !result.hasValue() && result.error().code == ErrorCode::WrongThread;
        });
        worker.join();
        CHECK(rejected && s.roots.size() == 1);
    } else {
        auto root = s.root(builder);
        if (name == "duplicate")
            CHECK(!builder.stageMember(10, s.next).hasValue() && s.roots.size() == 2);
        else if (name == "unkeyed_child")
            CHECK(!s.context(root).inject(s.child).hasValue() && s.children.size() == 1);
        else if (name == "omitted")
            CHECK(scope.prepareCommit().error().code == ErrorCode::ProvisionIncomplete);
        else if (name == "wrong_parent") {
            auto extra = builder.stageMember(11, s.next).value();
            s.run();
            CHECK(extra.ready().tryResult()->hasValue());
            CHECK(!builder.injectMember(20, s.context(extra), s.child).hasValue() && s.children.size() == 1);
            auto child = builder.injectMember(20, s.context(root), s.child).value();
            s.run();
            CHECK(child.ready().tryResult()->hasValue() && s.children.back()->observed == "71");
            scope.prepareCommit().value();
        }
    }
    s.finish(scope);
}
void plans()
{
    Scene s;
    auto scope = s.stopped();
    CHECK(!CoreReplacementAccess::statePlan(scope, s.kernel, s.members(), s.budget, true).hasValue());
    auto builder = CoreReplacementAccess::builder(scope, s.kernel).value();
    CHECK(!CoreReplacementAccess::statePlan(scope, s.kernel, {{10, {}, s.rootState}, {10, {}, {}}}, s.budget, true)
               .hasValue());
    CHECK(!CoreReplacementAccess::statePlan(scope, s.kernel, {{10, 99, s.rootState}}, s.budget, true).hasValue());
    CHECK(!CoreReplacementAccess::statePlan(scope, s.kernel, {{10, 11, s.rootState}, {11, 10, {}}}, s.budget, true)
               .hasValue());
    auto otherBudget = StateBudget::create();
    auto foreign = ownStateSnapshot({{"counter", 1}, "31"}, otherBudget).value();
    CHECK(!CoreReplacementAccess::statePlan(scope, s.kernel, {{10, {}, foreign}}, s.budget, true).hasValue());
    s.install(scope);
    CHECK(!CoreReplacementAccess::statePlan(scope, s.kernel, s.members(), s.budget, true).hasValue());
    s.root(builder);
    s.finish(scope);
}
/** @brief 重新申请构建权并核对恢复代次的任务来源和原始值。 */
void recovery()
{
    Scene s;
    auto scope = s.stopped();
    auto builder = CoreReplacementAccess::builder(scope, s.kernel).value();
    s.install(scope);
    auto candidate = s.root(builder);
    s.discard(scope);
    CHECK(!builder.stageMember(10, s.next).hasValue() && !InstanceStateAccess::receipt(candidate).hasValue());
    auto recovery = CoreReplacementAccess::builder(scope, s.kernel).value();
    s.install(scope);
    CHECK(!builder.stageMember(10, s.next).hasValue());
    s.roots.front()->value = "999"; // 保存的是独立原值，而非旧业务存储的视图。
    auto restored = recovery.stageMember(10, s.old).value();
    s.run();
    CHECK(restored.ready().tryResult()->hasValue() && s.roots.back()->observed == "31");
    CHECK(restored.snapshot().value().workload == WorkloadId(5));
    scope.prepareCommit(ReplacementCommitMode::Recovery).value();
    scope.commitPrepared().value();
    s.finish(scope, true);
}
void coldEpoch()
{
    Scene s;
    auto scope = s.stopped();
    auto builder = CoreReplacementAccess::builder(scope, s.kernel).value();
    s.install(scope);
    // 未封存的低层 Scope 允许外部依赖换代；不伪造实例 epoch，也不绕过 update 门禁。
    auto host = s.kernel.services().stage({"host"}, std::make_shared<int>(1)).value();
    host.publish().value();
    auto candidate = builder.stageMember(10, s.next, {}, {}, {ServiceRequirement::of<int>({"host"})}).value();
    s.run();
    CHECK(candidate.ready().tryResult()->hasValue() && s.roots.back()->observed == "31");
    const auto imported = InstanceStateAccess::receipt(candidate).value();
    CHECK(imported.key == 10 && imported.epoch == 1);
    auto reactivated = candidate.whenActiveAfter(imported.epoch);
    host.retire().value();
    s.run();
    CHECK(host.whenUnused().tryResult()->hasValue() && !reactivated.isReady());
    host.release().value();
    auto replacement = s.kernel.services().stage({"host"}, std::make_shared<int>(2)).value();
    replacement.publish().value();
    s.run();
    CHECK(reactivated.tryResult() && reactivated.tryResult()->hasValue());
    CHECK(candidate.snapshot().value().epoch == 2 && s.roots.size() == 3 && s.roots.back()->observed == "0");
    const auto receipt = InstanceStateAccess::receipt(candidate);
    const auto prepared = scope.prepareCommit();
    CHECK(!receipt.hasValue() && receipt.error().code == ErrorCode::ConfigConflict);
    CHECK(!prepared.hasValue() && prepared.error().code == ErrorCode::ConfigConflict);
    s.discard(scope);
    replacement.retire().value();
    replacement.release().value();
    s.finish(scope, true);
}
void rejected(bool budget)
{
    Scene s(false, false, !budget, budget ? 3 : maxReplacementStateBytes);
    auto scope = s.stopped();
    auto builder = CoreReplacementAccess::builder(scope, s.kernel).value();
    s.install(scope);
    auto candidate = builder.stageMember(10, s.next).value();
    s.run();
    CHECK(!candidate.ready().tryResult()->hasValue() && s.roots.size() == 1);
    CHECK(!InstanceStateAccess::receipt(candidate).hasValue() && s.budget->used() == 2);
    CHECK(!scope.prepareCommit().hasValue());
    s.finish(scope);
}
void legacy()
{
    Scene s(false, true);
    auto scope = s.stopped();
    auto builder = CoreReplacementAccess::builder(scope, s.kernel).value();
    s.install(scope, false);
    auto candidate = builder.stage(s.next).value();
    s.run();
    CHECK(candidate.ready().tryResult()->hasValue());
    scope.prepareCommit().value();
    scope.commitPrepared().value();
    s.finish(scope, true);
}
} // namespace
/** @brief 每次只执行一项状态准入场景，让构建和恢复各自保留独立回执。 */
int main(int argc, char** argv)
{
    try {
        CHECK(argc == 2);
        const std::string name = argv[1];
        if (name == "roundtrip")
            roundtrip();
        else if (name == "subtree_recovery")
            subtreeRecovery();
        else if (name == "plans")
            plans();
        else if (name == "recovery")
            recovery();
        else if (name == "cold_epoch")
            coldEpoch();
        else if (name == "budget" || name == "format")
            rejected(name == "budget");
        else if (name == "legacy")
            legacy();
        else if (name == "unkeyed_root" || name == "unkeyed_child" || name == "omitted" || name == "wrong_parent" ||
                 name == "duplicate" || name == "wrong_thread")
            guards(name);
        else
            CHECK(false);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
