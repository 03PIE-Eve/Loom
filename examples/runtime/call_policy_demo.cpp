/** @file call_policy_demo.cpp
 * @brief 通过类型化服务和不可变参数给两个子实例分配独立的调用预算。
 */
#include <plugin_runtime/composition.hpp>
#include <plugin_runtime/scoped_timer.hpp>
#include <plugin_runtime/testing/fixture.hpp>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>

using namespace plugin_runtime;
using namespace std::chrono_literals;

namespace {
/** @brief 不受信的选项只能缩短预算或关闭追踪，不携带调用身份、审批或服务键。 */
struct Policy {
    const std::chrono::milliseconds timeout;
    const bool trace;

    /** @brief 任一字段非法时拒绝整个请求，在创建子实例前完成检查。 */
    Result<Policy> derive(const std::map<std::string, int>& options) const
    {
        auto budget = timeout;
        auto tracing = trace;
        for (const auto& [key, value] : options) {
            if (key == "timeoutMs" && value > 0 && std::chrono::milliseconds(value) <= timeout)
                budget = std::chrono::milliseconds(value);
            else if (key == "trace" && (value == 0 || (trace && value == 1)))
                tracing = value != 0;
            else
                return Result<Policy>::failure(makeError(ErrorCode::InvalidArgument, "invalid call option"));
        }
        return Result<Policy>::success({budget, tracing});
    }
};

/** @brief 只在虚拟截止时间记录此次调用的实际来源和参数，不执行网络请求。 */
struct Gateway {
    /** @brief 记录值不含上下文、租约或任何可重放的调用凭据。 */
    struct Receipt {
        ContextSource source;
        Policy policy;
    };
    std::vector<Receipt> finished;
    const std::shared_ptr<IScheduler> scheduler;
    const std::shared_ptr<IClock> clock;

    /** @brief 服务只接收队列与时钟，不获取宿主的内核和注册表权限。 */
    Gateway(std::shared_ptr<IScheduler> queue, std::shared_ptr<IClock> time)
        : scheduler(std::move(queue)), clock(std::move(time)) {}

    /** @brief 在租约覆盖的异步操作内按值捕获策略，回调时从发起调用的子实例重新读取来源。 */
    Task<void> probe(const Context& caller, Policy policy)
    {
        auto timer = ScopedTimer::after(caller, scheduler, clock, policy.timeout,
            [this, caller, policy](CancellationToken) {
                auto origin = caller.source();
                if (!origin.hasValue()) return failedTask(origin.error());
                finished.push_back({origin.value(), policy});
                return completedTask();
            });
        return timer.hasValue() ? timer.value().finished() : failedTask(timer.error());
    }
};

/** @brief 由宿主将默认值和真实子树绑定。隔离操作同步切换服务域和追踪规则。 */
struct Branch {
    Context owner;
    Policy defaults;

    /** @brief 跨域保留预算上限，清除追踪并禁止在该域重新开启。 */
    Branch isolate(RealmId realm) const
    {
        return {owner.isolate("gateway", realm).value(), {defaults.timeout, false}};
    }

    /** @brief 固定服务键并通过本域提交的租约调用，等待调用结束才完成子激活。 */
    Result<Instance> start(const std::map<std::string, int>& options) const
    {
        auto derived = defaults.derive(options);
        if (!derived.hasValue()) return Result<Instance>::failure(derived.error());
        return whenServices(owner, [policy = derived.value()](Context child, ServiceRef<Gateway> ref) {
            return ref.invoke([&](Gateway& endpoint) { return endpoint.probe(child, policy); });
        }, ServiceInput<Gateway>{{"gateway"}});
    }
};

/** @brief 断言不依赖调试构建。 */
void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

/** @brief 核对续接所见的实例与代次，防止用父身份或兄弟身份记账。 */
void verify(const Gateway::Receipt& receipt, const Instance& child, std::chrono::milliseconds budget, bool trace)
{
    const auto state = child.snapshot().value();
    check(state.state == InstanceState::Active && receipt.source.instance == state.instance &&
          receipt.source.epoch == state.epoch && receipt.source.runtime == state.runtime, "wrong caller");
    check(receipt.policy.timeout == budget && receipt.policy.trace == trace, "policy changed during call");
}
} // namespace

/** @brief 长调用先发，短调用先结束；第三个隔离调用必须等待自己的服务。 */
int main()
{
    try {
        testing::Fixture app;
        auto shared = std::make_shared<Gateway>(app.scheduler, app.clock);
        auto binding = app.publish({"gateway"}, shared).value();
        auto runtime = app.kernel.registerPlugin("owner", [](Context) { return completedTask(); }).value();
        auto root = app.kernel.mount(runtime).value();
        app.drain().value();
        const auto active = root.whenActiveAfter().tryResult();
        check(active && active->hasValue(), "parent did not start");
        const Branch parent{active->value(), {50ms, true}};
        const auto realm = app.kernel.services().createRealm().value();
        const auto isolated = parent.isolate(realm);
        for (const auto* field : {"caller", "approved", "capabilities", "realm"}) {
            const auto denied = parent.start({{"timeoutMs", 1}, {field, 1}});
            check(!denied.hasValue() && denied.error().code == ErrorCode::InvalidArgument, "trusted field accepted");
        }
        check(!parent.start({{"timeoutMs", 51}}).hasValue() &&
              !parent.start({{"timeoutMs", 0}}).hasValue() &&
              !isolated.start({{"trace", 1}}).hasValue() &&
              root.snapshot().value().children == 0, "policy widened or invalid child created");

        auto stream = parent.start({}).value();
        std::map<std::string, int> overrides{{"timeoutMs", 5}, {"trace", 0}};
        auto measure = parent.start(overrides).value();
        overrides.clear();
        auto waiting = isolated.start({}).value();
        app.drain().value();
        check(binding.snapshot().value().activeCalls == 2 &&
              waiting.snapshot().value().state == InstanceState::Pending, "cross-realm fallback");
        app.advance(5ms).value();
        check(shared->finished.size() == 1 && binding.snapshot().value().activeCalls == 1, "short call missing");
        verify(shared->finished.front(), measure, 5ms, false);
        auto local = std::make_shared<Gateway>(app.scheduler, app.clock);
        auto privateBinding = app.publish({"gateway", 1, realm}, local).value();
        app.drain().value();
        app.advance(45ms).value();
        check(shared->finished.size() == 2 && local->finished.empty(), "deadlines interfered");
        verify(shared->finished.back(), stream, 50ms, true);
        app.advance(5ms).value();
        check(local->finished.size() == 1 && shared->finished.size() == 2, "wrong provider");
        verify(local->finished.front(), waiting, 50ms, false);
        check(parent.defaults.trace && parent.defaults.timeout == 50ms, "parent modified");
        // 在续接前关闭父代，已经捕获的策略不能继续产生回执或发起新调用。
        auto pending = parent.start({}).value();
        app.drain().value();
        check(binding.snapshot().value().activeCalls == 1, "missing pending call");
        auto stopped = root.stop();
        app.drain().value();
        check(stopped.isReady() && stopped.tryResult()->value().quiescent &&
              pending.snapshot().value().state == InstanceState::Disposed, "pending call did not drain");
        app.advance(50ms).value();
        check(!parent.start({}).hasValue() && shared->finished.size() == 2 &&
              binding.snapshot().value().activeCalls == 0, "retired caller reused");
        app.withdraw(privateBinding).value();
        app.withdraw(binding).value();
        app.finish().value();
        std::cout << "Measurement 5ms, stream 50ms, isolated 50ms without tracing; "
                     "7 invalid options refused before activation\n";
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
