/** @file readiness_demo.cpp
 * @brief 同一工作区内仅按根目录就绪状态停启搜索增强，使用真实服务租约隔离旧事件。
 */
#include <plugin_runtime/composition.hpp>
#include <plugin_runtime/testing/fixture.hpp>
#include <plugin_runtime/scoped_timer.hpp>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

using namespace plugin_runtime;

namespace {
/** @brief 只在根目录可以搜索时发布，撤回即令在用引用失效。 */
struct SearchReady {};

/** @brief 模拟工作区来源。状态通知在所属线程按本次绑定的修订处理。 */
struct Workspace {
    /** @brief 区分工作区缺席、只选工作区和已选根目录。 */
    enum class Scope { None, Selected, Root };
    Instance signal;
    unsigned revision = 0;
    Scope scope = Scope::None;

    /** @brief 只在就绪条件变化时换信号代次，重复和过期通知不触碰子实例。 */
    void changed(unsigned next, Scope value)
    {
        if (next <= revision) return;
        if ((scope == Scope::Root) != (value == Scope::Root)) {
            const auto expected = signal.snapshot().value().revision;
            signal.update(value == Scope::Root ? "ready" : "waiting", expected).value();
        }
        revision = next;
        scope = value;
    }
};

/** @brief 信号子代与工作区一同退役，普通服务不会因失去根目录而消失。 */
Runtime workspace()
{
    const auto signal = definePlugin({ServiceOutput::of<SearchReady>({"search.ready"}, false)}, [](Context ctx) {
        if (ctx.config() == "ready") ctx.provide({"search.ready"}, std::make_shared<SearchReady>()).value();
        return completedTask();
    });
    return definePlugin({ServiceOutput::of<Workspace>({"workspace"})}, [signal](Context ctx) {
        auto child = ctx.inject(signal, "waiting").value();
        ctx.provide({"workspace"}, std::make_shared<Workspace>(Workspace{child})).value();
        return completedTask();
    });
}

/** @brief 发布与断言均经过实际绑定，退出时必须等待所有子实例。 */
void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}
} // namespace

/** @brief 对照状态边沿、连续通知、单次超时和整代退役。 */
int main()
{
    try {
        using Scope = Workspace::Scope;
        int starts = 0, stops = 0;
        testing::Fixture app;
        auto source = app.kernel.registerRuntime("source", workspace()).value();
        auto provider = app.kernel.mount(source).value();
        auto panel = definePlugin({}, [&](Context ctx, ServiceRef<Workspace>) {
            whenServices(ctx, [&](Context child, ServiceRef<SearchReady>) {
                ++starts;
                return child.onCleanup([&](CleanupContext) {
                    ++stops;
                    return completedTask();
                }).value().ready();
            }, ServiceInput<SearchReady>{{"search.ready"}}).value();
            return completedTask();
        }, ServiceInput<Workspace>{{"workspace"}});
        auto browser = app.kernel.mount(app.kernel.registerRuntime("browser", panel).value()).value();
        app.drain().value();
        const auto epoch = browser.snapshot().value().epoch;
        const auto original = app.kernel.services().find<Workspace>({"workspace"}).value();
        const auto notify = [](const auto& binding, unsigned revision, Scope scope) {
            return binding.withService([&](Workspace& service) { service.changed(revision, scope); });
        };
        const auto expect = [&](int opened, int closed) {
            app.drain().value();
            original.withService([](Workspace& service) {
                const auto target = service.signal.operation().value().target.tryResult();
                check(target && target->hasValue() && target->value().outcome == StableOutcome::Active,
                      "readiness signal did not settle");
            }).value();
            const auto view = browser.snapshot().value();
            check(view.state == InstanceState::Active && view.epoch == epoch && view.committedLeases == 1,
                  "ordinary consumer restarted");
            check(starts == opened && stops == closed, "unexpected search lifecycle");
            check(app.kernel.services().find<SearchReady>({"search.ready"}).hasValue() == (opened > closed),
                  "unexpected readiness");
        };
        expect(0, 0);
        notify(original, 1, Scope::Root).value();
        expect(1, 0);
        const auto first = app.kernel.services().find<SearchReady>({"search.ready"}).value();
        const auto active = browser.whenActiveAfter().tryResult();
        check(active && active->hasValue(), "browser context unavailable");
        const auto context = active->value();
        auto request = first.invoke([&](SearchReady&) {
            return ScopedTimer::after(context, app.scheduler, app.clock, std::chrono::milliseconds(5),
                [](CancellationToken) {
                    return failedTask(makeError(ErrorCode::OperationCancelled, "query deadline"));
                }).value().finished();
        });
        app.drain().value();
        check(!request.isReady(), "query deadline fired early");
        app.advance(std::chrono::milliseconds(5)).value();
        expect(1, 0);
        check(request.isReady() && !request.tryResult()->hasValue() &&
              request.tryResult()->error().code == ErrorCode::OperationCancelled, "query did not time out");
        for (unsigned i = 2; i <= 1001; ++i) notify(original, i, Scope::Root).value();
        check(app.drain().value() == 0, "duplicate notifications scheduled work");
        notify(original, 1002, Scope::Selected).value();
        expect(1, 1);
        notify(original, 1003, Scope::None).value();
        notify(original, 1002, Scope::Root).value();
        expect(1, 1);
        notify(original, 1004, Scope::Root).value();
        expect(2, 1);
        check(!first.withService([](SearchReady&) {}).hasValue(), "retired readiness still usable");

        // 同一轮抖动中途不排空队列，不对外发布已经被取代的就绪目标。
        notify(original, 1005, Scope::None).value();
        notify(original, 1006, Scope::Root).value();
        notify(original, 1007, Scope::Selected).value();
        expect(2, 2);
        notify(original, 1008, Scope::Root).value();
        expect(3, 2);

        auto stopped = provider.stop();
        app.drain().value();
        check(stopped.isReady() && stopped.tryResult()->value().quiescent && stops == 3 &&
              browser.snapshot().value().state == InstanceState::Pending, "permanent withdrawal failed");
        auto replacement = app.kernel.mount(source).value();
        app.drain().value();
        const auto current = app.kernel.services().find<Workspace>({"workspace"}).value();
        notify(current, 1, Scope::Root).value();
        app.drain().value();
        check(!notify(original, 1009, Scope::None).hasValue(), "old event reached replacement");
        app.drain().value();
        check(replacement.snapshot().value().state == InstanceState::Active && starts == 4 && stops == 3 &&
              browser.snapshot().value().epoch != epoch, "new binding did not activate");
        app.finish().value();
        check(stops == 4, "search leaked");
        std::cout << "Ready -> degraded -> unavailable -> ready, 1000 duplicates: 0 jobs, "
                     "rebind: 4 starts / 4 stops in total\n";
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
