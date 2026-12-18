/** @file lifecycle_model.cpp
 * @brief 对照独立的强依赖状态机，逐步重放双域服务和托管子树的生命周期。
 */
#include <plugin_runtime/testing/fixture.hpp>
#include <array>
#include <iostream>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

using namespace plugin_runtime;

namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)
using State = InstanceState;

/** @brief 记录稳定态的业务事实。未挂载用 Disposed 表示，代号仅在本实例内递增。 */
struct Model {
    bool parent = false;
    bool local = false;
    bool failNext = false;
    State state = State::Disposed;
    ConfigRevision revision = 0;
    Epoch epoch = 0;
    std::array<int, 2> inputs{};
    int starts = 0;
    int operations = 0;
    int error = -1;

    /** @brief 初次激活、显式变更与依赖变更各产生一次新目标。 */
    void activate()
    {
        ++operations;
        if (!inputs[local]) {
            state = State::Pending;
            return;
        }
        ++starts;
        ++epoch;
        state = std::exchange(failNext, false) ? State::Failed : State::Active;
    }

    /** @brief 缺少前提的动作跳过，便于删除前序动作后直接重放。 */
    void apply(char action, int step)
    {
        error = -1;
        const bool child = state != State::Disposed;
        switch (action) {
        case 'm': parent = true; break;
        case 'i': case 'I':
            if (parent && !child) {
                local = action == 'I';
                revision = 1;
                epoch = 0;
                failNext = false;
                activate();
            }
            break;
        case 'p': case 'P': case 'w': case 'W': {
            const bool domain = action == 'P' || action == 'W';
            const bool publish = action == 'P' || action == 'p';
            if (publish == (inputs[domain] != 0)) break;
            inputs[domain] = publish ? step : 0;
            if (domain == local && (state == State::Pending || state == State::Active)) activate();
            break;
        }
        case 'f': case 'u':
            if (child) {
                ++revision;
                failNext = action == 'f';
                activate();
            }
            break;
        case 'r':
            if (state == State::Failed) activate();
            else if (child) error = static_cast<int>(ErrorCode::InvalidArgument);
            break;
        case 's': parent = false; state = State::Disposed; break;
        default: throw std::runtime_error("unknown action");
        }
    }
};

/** @brief 真实插件从绑定读取标识，用配置修订和代次生成输出，失败时回滚暂存输出。 */
struct Run {
    testing::Fixture app;
    RealmId realm = app.kernel.services().createRealm().value();
    std::optional<Instance> parent, child;
    std::array<std::optional<ProviderHandle>, 2> providers;
    std::optional<ServiceRef<std::string>> previous;
    std::set<OperationId> seen;
    std::optional<OperationHandle> issued;
    int starts = 0, cleaned = 0, settlements = 0;
    std::size_t queue = 0;
    bool fail = false;
    Runtime root = app.kernel.registerPlugin("parent", [](Context) { return completedTask(); }).value();
    Runtime reader = app.kernel.registerPlugin("reader", [this](Context context) {
        ++starts;
        context.onCleanup([this](CleanupContext) {
            ++cleaned;
            return completedTask();
        }).value();
        int marker = 0;
        context.consume<int>({"input"}).value().withService([&](int& value) { marker = value; }).value();
        const auto value = std::to_string(marker) + "/" + context.config() + "/" +
                           std::to_string(context.identity().value().epoch);
        context.provide({"output"}, std::make_shared<std::string>(value)).value();
        if (std::exchange(fail, false)) return failedTask(makeError(ErrorCode::ActivationFailed, "injected"));
        return completedTask();
    }, {ServiceRequirement::of<int>({"input"})}, {ServiceOutput::of<std::string>({"output"})}).value();

    /** @brief 以虚拟时间推进一次，超出上界直接使序列失败。 */
    void pump()
    {
        const auto advanced = app.advance(std::chrono::milliseconds(1), 256);
        CHECK(advanced.hasValue());
        queue += advanced.value();
    }

    /** @brief 正常停止必须等待父子清理完毕。 */
    void stop(bool failed)
    {
        if (!parent) return;
        const auto closed = parent->stop();
        pump();
        const auto result = closed.tryResult();
        CHECK(result && result->hasValue() && result->value().quiescent);
        // 激活失败也出现在静止回执，只有最后一代仍停在 Failed 时保留这条历史错误。
        const auto& errors = result->value().errors;
        CHECK(errors.size() == std::size_t(failed));
        if (failed) CHECK(errors.front().phase == "effect.setup" && errors.front().code == ErrorCode::ActivationFailed);
        if (child) CHECK(child->snapshot().value().state == State::Disposed);
        child.reset();
        parent.reset();
    }

    /** @brief 在直接命令返回时就订阅，自动恢复的操作在首次发现时订阅。 */
    void observe(const OperationHandle& operation)
    {
        if (!seen.insert(operation.id).second) return;
        (void)operation.target.thenOn(app.scheduler, [this](const Result<StableReport>& result) {
            if (result.hasValue()) ++settlements;
        });
    }

    /** @brief 通过公开入口执行一条动作，返回同步错误类别。 */
    int perform(char action, int step, bool failed)
    {
        if (action == 'm' && !parent) parent.emplace(app.kernel.mount(root).value());
        if ((action == 'i' || action == 'I') && parent && !child) {
            const auto ready = parent->whenActiveAfter().tryResult();
            CHECK(ready && ready->hasValue());
            auto context = ready->value();
            if (action == 'I') context = context.isolate("input", realm).value();
            fail = false;
            child.emplace(context.inject(reader, "1").value());
            issued.emplace(child->operation().value());
        }
        if (action == 'p' || action == 'P') {
            const bool local = action == 'P';
            if (!providers[local])
                providers[local].emplace(app.publish<int>({"input", 1, local ? realm : RealmId{1}},
                                                          std::make_shared<int>(step)).value());
        }
        if (action == 'w' || action == 'W') {
            auto& provider = providers[action == 'W'];
            if (provider) {
                provider->retire().value();
                pump();
                provider->release().value();
                provider.reset();
            }
        }
        if ((action == 'u' || action == 'f') && child) {
            fail = action == 'f';
            const auto revision = child->snapshot().value().revision;
            issued.emplace(child->update(std::to_string(revision + 1), revision).value());
        }
        if (action == 'r' && child) {
            const auto retry = child->retry();
            if (!retry.hasValue()) return static_cast<int>(retry.error().code);
            issued.emplace(retry.value());
        }
        if (issued) observe(*issued);
        if (action == 's') stop(failed);
        return -1;
    }

    /** @brief 每个操作只登记一个观察者。对照稳定回执的目标、修订和启动代。 */
    void receipt(const InstanceSnapshot& snapshot)
    {
        const auto operation = child->operation().value();
        CHECK(operation.instance == snapshot.instance && operation.revision == snapshot.revision);
        const auto target = operation.target.tryResult();
        CHECK(target && target->hasValue());
        const auto& report = target->value();
        CHECK(report.revision == snapshot.revision);
        CHECK(report.epoch == (snapshot.state == State::Pending ? 0 : snapshot.epoch));
        const auto outcome = snapshot.state == State::Active ? StableOutcome::Active :
            snapshot.state == State::Failed ? StableOutcome::Failed : StableOutcome::PendingMissingDependency;
        CHECK(report.outcome == outcome);
        if (issued) {
            CHECK(issued->instance == snapshot.instance && issued->revision == snapshot.revision);
            CHECK(issued->id == operation.id && issued->target.tryResult() == target);
            issued.reset();
        } else if (!seen.count(operation.id)) {
            observe(operation);
            pump();
        }
    }

    /** @brief 每步记录期望与实际状态、错误类别、绑定和清理差额，再核对逐个资源。 */
    void verify(const Model& model, int error, bool changed)
    {
        const auto tree = app.kernel.snapshot(KernelView::Tree).value();
        const auto bindings = app.kernel.services().snapshot().value();
        const bool live = model.state == State::Active;
        const bool exists = model.state != State::Disposed;
        const auto expectedBindings = std::size_t(model.inputs[0] != 0) + (model.inputs[1] != 0) + live;
        const auto expectedNodes = std::size_t(model.parent) + exists;
        const auto snapshot = child ? std::optional<InstanceSnapshot>(child->snapshot().value()) : std::nullopt;
        const auto state = snapshot ? snapshot->state : State::Disposed;
        const auto failure = snapshot && snapshot->failure ? static_cast<int>(snapshot->failure->code) : -1;
        const auto expectedFailure = model.state == State::Failed ? static_cast<int>(ErrorCode::ActivationFailed) : -1;
        const auto output = app.kernel.services().find<std::string>({"output"});
        std::string actual = "-", expected = "-";
        if (output.hasValue()) output.value().withService([&](std::string& value) { actual = value; }).value();
        if (live) expected = std::to_string(model.inputs[model.local]) + "/" + std::to_string(model.revision) +
                             "/" + std::to_string(model.epoch);
        if (snapshot) {
            std::cout << " instance=" << snapshot->instance.value() << " workload=" << snapshot->workload.value()
                      << " operation=" << child->operation().value().id.value()
                      << " expectedRealm=" << (model.local ? realm : RealmId{1}).value();
        }
        for (const auto& binding : bindings)
            std::cout << ' ' << binding.key.name << '=' << binding.key.realm.value() << '/' << binding.id.value();
        std::cout << " beforeReceipt=" << queue << std::flush;
        if (snapshot) receipt(*snapshot);
        std::cout << " queue=" << queue << " state=" << int(model.state) << '/' << int(state)
                  << " revision=" << (exists ? model.revision : 0) << '/' << (snapshot ? snapshot->revision : 0)
                  << " epoch=" << (exists ? model.epoch : 0) << '/' << (snapshot ? snapshot->epoch : 0)
                  << " error=" << model.error << '/' << error << " failure=" << expectedFailure << '/' << failure
                  << " nodes=" << expectedNodes << '/' << tree.instances.size()
                  << " bindings=" << expectedBindings << '/' << bindings.size()
                  << " leases=" << live << '/' << (snapshot ? snapshot->committedLeases : 0)
                  << " starts=" << model.starts << '/' << starts << " cleanup=" << (model.starts - live) << '/' << cleaned
                  << " settled=" << model.operations << '/' << settlements
                  << " output=" << expected << ',' << actual << std::endl;
        CHECK(!tree.deliveryBlocked && tree.instances.size() == expectedNodes);
        CHECK(bool(parent) == model.parent && bool(child) == exists);
        CHECK(model.state == state && error == model.error && failure == expectedFailure);
        CHECK(starts == model.starts && cleaned == starts - live);
        CHECK(settlements == model.operations && seen.size() == static_cast<std::size_t>(settlements));
        CHECK(bindings.size() == expectedBindings && output.hasValue() == live && actual == expected);
        if (!live) CHECK(output.error().code == ErrorCode::DependencyMissing);
        if (previous && (!live || changed)) CHECK(!previous->withService([](std::string&) {}).hasValue());
        previous.reset();
        if (live) previous.emplace(output.value());
        if (parent) {
            const auto rootSnapshot = parent->snapshot().value();
            CHECK(rootSnapshot.state == State::Active && rootSnapshot.children == std::size_t(exists));
            CHECK(rootSnapshot.epoch == 1 && !rootSnapshot.quarantined);
            if (snapshot) CHECK(snapshot->parent == rootSnapshot.instance);
        }
        if (snapshot) {
            CHECK(!snapshot->deliveryBlocked && !snapshot->quarantined && snapshot->epoch == model.epoch);
            CHECK(snapshot->revision == model.revision && snapshot->committedLeases == std::size_t(live));
            const auto deps = child->dependencies().value();
            CHECK(deps.size() == 1 && deps[0].key.realm == (model.local ? realm : RealmId{1}));
            CHECK(bool(deps[0].error) == !model.inputs[model.local]);
            if (deps[0].error) CHECK(deps[0].error->code == ErrorCode::DependencyMissing);
        }
        for (const auto& binding : bindings) {
            CHECK(!binding.deliveryBlocked && binding.activeCalls == 0 && binding.state == BindingState::Published);
            const bool local = binding.key.realm == realm;
            const bool input = binding.key.name == "input";
            CHECK(binding.committedLeases == std::size_t(input && live && model.local == local));
            if (input) {
                CHECK(model.inputs[local] && providers[local]);
                CHECK(binding.id == providers[local]->snapshot().value().id);
            }
        }
    }

    /** @brief 单独排空最终撤回，不让隐式析构掩盖遗留任务或绑定。 */
    void replay(const std::string& actions)
    {
        Model model;
        int step = 0;
        for (char action : actions) {
            std::cout << ++step << ' ' << action << std::flush;
            const auto before = model.operations;
            const bool failed = model.state == State::Failed;
            model.apply(action, step);
            const int error = perform(action, step, failed);
            pump();
            verify(model, error, before != model.operations);
        }
        stop(model.state == State::Failed);
        CHECK(cleaned == starts && settlements == model.operations);
        for (auto& provider : providers)
            if (provider) app.withdraw(*provider, 256).value();
        app.finish(256).value();
        std::cout << "finish steps=" << step << " retained=0" << std::endl;
    }
};
} // namespace

/** @brief CTest 固定回归覆盖待依赖撤父、失败后换域、重试和反复恢复。 */
int main(int argc, char** argv)
{
    try {
        Run run;
        if (argc == 2) run.replay(argv[1]);
        else {
            run.replay("mipf");
            Run recovery;
            recovery.replay("mispmIPfWrPruwWPsmiupfwprrs");
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "check=" << error.what() << std::endl;
        return 1;
    }
}
