/** @file composition.cpp
 * @brief 用实际子实例验证组合式 SDK 的契约、绑定与清理顺序。
 */
#include <plugin_runtime/composition.hpp>
#include <plugin_runtime/testing/fixture.hpp>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

using namespace plugin_runtime;
using testing::Fixture;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

namespace {
/** @brief 启动没有声明依赖的父代，所有可选服务只由子实例消费。 */
Instance parent(Fixture& app)
{
    auto runtime = app.kernel.registerPlugin("parent", [](Context) { return completedTask(); }).value();
    auto instance = app.kernel.mount(runtime).value();
    app.drain().value();
    return instance;
}

/** @brief 两次发布和两次解绑，父停止后禁止晚到服务恢复观察。 */
void observer()
{
    Fixture app;
    auto root = parent(app);
    const auto ctx = root.whenActiveAfter().tryResult()->value();
    std::vector<int> trace;
    std::optional<ServiceRef<int>> old;
    auto child = observeService<int>(ctx, {"x"}, [&](std::optional<ServiceRef<int>> value) {
        if (value) {
            value->withService([&](int x) { trace.push_back(x); }).value();
            old = value;
        } else trace.push_back(0);
    }).value();
    app.drain().value();
    CHECK(trace.empty() && child.snapshot().value().state == InstanceState::Pending);
    auto first = app.publish({"x"}, std::make_shared<int>(1)).value();
    app.drain().value();
    CHECK(child.snapshot().value().committedLeases == 1 && root.snapshot().value().committedLeases == 0);
    app.withdraw(first).value();
    CHECK(old && !old->withService([](int) {}).hasValue());
    auto second = app.publish({"x"}, std::make_shared<int>(2)).value();
    app.drain().value();
    CHECK(root.snapshot().value().epoch == ctx.identity().value().epoch);
    auto stopped = root.stop();
    app.drain().value();
    CHECK(stopped.tryResult()->value().quiescent && child.snapshot().value().state == InstanceState::Disposed);
    app.withdraw(second).value();
    auto late = app.publish({"x"}, std::make_shared<int>(3)).value();
    app.drain().value();
    CHECK(trace == std::vector<int>({1, 0, 2, 0}));
    CHECK(!observeService<int>(ctx, {"x"}, [](auto) {}).hasValue());
    app.withdraw(late).value();
    app.finish().value();
}

/** @brief 类型、版本和能力不一致均须重试。激活回调失败时也会执行先前登记的撤销。 */
void incompatible()
{
    Fixture app;
    auto root = parent(app);
    auto ctx = root.whenActiveAfter().tryResult()->value();
    int attached = 0, detached = 0;
    auto child = observeService<int>(ctx, {"x"}, [&](auto ref) {
        if (!ref) ++detached;
        else if (++attached == 1) throw std::runtime_error("injected");
    }, 2, {"read"}).value();
    for (int i = 0; i < 3; ++i) {
        auto bad = i == 0 ? app.publish({"x"}, std::make_shared<double>(1.0)).value()
                          : app.publish({"x"}, std::make_shared<int>(1),
                                        i == 1 ? ServiceMetadata{1, {"read"}} : ServiceMetadata{2, {}}).value();
        if (i) child.retry().value();
        app.drain().value();
        CHECK(child.snapshot().value().failure->code == ErrorCode::DependencyVersion);
        app.withdraw(bad).value();
    }
    auto ok = app.publish({"x"}, std::make_shared<int>(7), {2, {"read"}}).value();
    app.drain().value();
    CHECK(child.snapshot().value().state == InstanceState::Failed && attached == 0);
    child.retry().value();
    app.drain().value();
    CHECK(child.snapshot().value().state == InstanceState::Failed && attached == 1 && detached == 1);
    child.retry().value();
    app.drain().value();
    CHECK(child.snapshot().value().state == InstanceState::Active && attached == 2);
    app.withdraw(ok).value();
    CHECK(detached == 2);
    app.finish().value();
}

/** @brief 两种到达顺序均等待齐备，旧代异步清理阻塞替换，兄弟不跟随重启。 */
void combination(bool reverse)
{
    Fixture app;
    auto root = parent(app);
    auto ctx = root.whenActiveAfter().tryResult()->value();
    auto sibling = ctx.inject(Runtime([](Context) { return completedTask(); })).value();
    int starts = 0;
    Promise<void> gate;
    auto child = whenServices(ctx, [&](Context local, ServiceRef<int> x, ServiceRef<double> y) {
        x.withService([](int n) { CHECK(n == 1); }).value();
        y.withService([](double n) { CHECK(n == 2.0); }).value();
        ++starts;
        return local.onCleanup([&](CleanupContext) { return gate.task(); }).value().ready();
    }, ServiceInput<int>{{"x"}}, ServiceInput<double>{{"y"}}).value();
    auto a = [&] { return app.publish({"x"}, std::make_shared<int>(1)).value(); };
    auto b = [&] { return app.publish({"y"}, std::make_shared<double>(2.0)).value(); };
    auto first = reverse ? b() : a();
    app.drain().value();
    CHECK(starts == 0 && child.snapshot().value().state == InstanceState::Pending);
    const auto siblingEpoch = sibling.snapshot().value().epoch;
    auto second = reverse ? a() : b();
    app.drain().value();
    CHECK(starts == 1 && child.snapshot().value().committedLeases == 2);
    auto x = reverse ? second : first;
    CHECK(!app.withdraw(x).hasValue());
    CHECK(!app.publish({"x"}, std::make_shared<int>(9)).hasValue());
    gate.resolve();
    app.withdraw(x).value();
    auto replacement = a();
    app.drain().value();
    CHECK(starts == 2 && sibling.snapshot().value().epoch == siblingEpoch);
    CHECK(root.snapshot().value().epoch == ctx.identity().value().epoch);
    app.withdraw(replacement).value();
    app.withdraw(reverse ? first : second).value();
    app.finish().value();
}

/** @brief 隔离后同键条件合并，禁止跨域回退、异型冲突和超出实例预算。 */
void contracts()
{
    Fixture app({2, 2, 2});
    auto root = parent(app);
    auto realm = app.kernel.services().createRealm().value();
    auto ctx = root.whenActiveAfter().tryResult()->value().isolate("x", realm).value();
    auto foreign = app.publish({"x"}, std::make_shared<int>(1), {4, {"read", "write"}}).value();
    ServiceKey key{"x", 1, realm};
    auto conflict = whenServices(ctx, [](Context, auto, auto) { return completedTask(); },
                                 ServiceInput<int>{{"x"}}, ServiceInput<double>{key});
    CHECK(conflict.error().code == ErrorCode::InvalidArgument && root.snapshot().value().children == 0);
    auto child = whenServices(ctx, [](Context, auto, auto) { return completedTask(); },
                              ServiceInput<int>{{"x"}, 1, {"read"}}, ServiceInput<int>{key, 3, {"write"}}).value();
    app.drain().value();
    CHECK(child.snapshot().value().state == InstanceState::Pending);
    CHECK(observeService<int>(ctx, {"y"}, [](auto) {}).error().code == ErrorCode::ResourceExhausted);
    auto deps = child.dependencies().value();
    CHECK(deps.size() == 1 && deps[0].minimumMinor == 3 && deps[0].capabilities.size() == 2);
    auto local = app.publish(key, std::make_shared<int>(2), {3, {"read", "write"}}).value();
    app.drain().value();
    CHECK(child.snapshot().value().committedLeases == 1 && local.snapshot().value().committedLeases == 1);
    CHECK(foreign.snapshot().value().committedLeases == 0);
    app.withdraw(local).value();
    app.withdraw(foreign).value();
    app.finish().value();
}

/** @brief 声明式入口按原规则暂存输出，拒绝未声明项、重复项和所有权联合环。 */
void declarations()
{
    Fixture app;
    auto root = parent(app);
    auto ctx = root.whenActiveAfter().tryResult()->value();
    const ServiceInput<int> input{{"x"}};
    const auto output = ServiceOutput::of<int>({"y"});
    auto start = [](Context local, ServiceRef<int> x) {
        x.withService([&](int n) { local.provide({"y"}, std::make_shared<int>(n)).value(); }).value();
        return completedTask();
    };
    auto plugin = definePlugin({output}, start, input);
    CHECK(plugin.requirements().size() == 1 && plugin.outputs().size() == 1);
    auto child = ctx.inject(plugin).value();
    app.drain().value();
    CHECK(!app.kernel.services().find<int>({"y"}).hasValue());
    auto value = app.publish({"x"}, std::make_shared<int>(4)).value();
    app.drain().value();
    CHECK(child.snapshot().value().state == InstanceState::Active);
    CHECK(ctx.consume<int>({"y"}).error().code == ErrorCode::DependencyCycle);
    auto invalid = ctx.inject(definePlugin({}, [](Context local) {
        CHECK(!local.provide({"unknown"}, std::make_shared<int>(1)).hasValue());
        return completedTask();
    })).value();
    app.drain().value();
    CHECK(invalid.snapshot().value().state == InstanceState::Failed);
    CHECK(!app.kernel.services().find<int>({"unknown"}).hasValue());
    bool rejected = false;
    try { (void)definePlugin({output, output}, start, input); }
    catch (const std::invalid_argument&) { rejected = true; }
    CHECK(rejected);
    app.withdraw(value).value();
    app.finish().value();
}
} // namespace

/** @brief 各场景独立运行，输出首个违反的断言。 */
int main(int argc, char** argv)
{
    try {
        const std::string name = argc == 2 ? argv[1] : "";
        if (name == "observer") observer();
        else if (name == "incompatible") incompatible();
        else if (name == "forward" || name == "reverse") combination(name == "reverse");
        else if (name == "contracts") contracts();
        else if (name == "declarations") declarations();
        else return EXIT_FAILURE;
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
