/** @file dependency.cpp
 * @brief 使用公开 SDK 验证必需服务的缺席、出现、撤回、恢复及实例退出。
 */
#include <plugin_runtime/composition.hpp>
#include <plugin_runtime/testing/fixture.hpp>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

using namespace plugin_runtime;

namespace {
/** @brief 检查运行时条件，失败时抛出携带阶段说明的异常。 */
void check(bool pass, const char* message)
{
    if (!pass) throw std::runtime_error(message);
}

#ifdef _WIN32
/** @brief 获取当前进程已装载模块的路径，空句柄表示主程序。 */
std::filesystem::path image(HMODULE module)
{
    wchar_t name[32768];
    const auto length = GetModuleFileNameW(module, name, 32768);
    check(length != 0 && length < 32768, "unknown image location");
    return name;
}
#endif

/** @brief 定义一个依赖摄氏温度服务、在激活后发布华氏温度的插件。 */
Runtime thermometer()
{
    return definePlugin({ServiceOutput::of<int>({"fahrenheit"})},
        [](Context ctx, ServiceRef<int> sensor) {
            int degrees = 0;
            auto read = sensor.withService([&](int celsius) { degrees = celsius * 9 / 5 + 32; });
            if (!read.hasValue()) return failedTask(read.error());
            auto output = ctx.provide({"fahrenheit"}, std::make_shared<int>(degrees));
            return output.hasValue() ? completedTask() : failedTask(output.error());
        }, ServiceInput<int>{{"celsius"}});
}

/** @brief 确认已撤回的输出拒绝服务调用，并且不会进入回调。 */
void checkStale(const ServiceRef<int>& ref)
{
    bool called = false;
    auto result = ref.withService([&](int) { called = true; });
    check(!result.hasValue() && !called, "retired output still callable");
}
} // namespace

/** @brief 挂载同一实例并驱动提供者变化，核验代次和清理回执，成功返回零。 */
int main()
{
    try {
#ifdef _WIN32
        const auto core = GetModuleHandleW(L"plugin_runtime_core.dll");
        check(core && std::filesystem::equivalent(image(core),
            image(nullptr).parent_path() / "plugin_runtime_core.dll"), "wrong Core image");
        std::cout << "Core loaded from executable directory" << std::endl;
#endif
        testing::Fixture app;
        const auto plugin = app.kernel.registerRuntime("thermometer", thermometer()).value();
        const auto instance = app.kernel.mount(plugin).value();
        const auto services = app.kernel.services();
        const auto pending = [&](const char* step) {
            app.drain().value();
            check(instance.snapshot().value().state == InstanceState::Pending, "expected Pending");
            const auto deps = instance.dependencies().value();
            check(deps.size() == 1 && deps[0].key.name == "celsius" && deps[0].key.interfaceMajor == 1 &&
                deps[0].error && deps[0].error->phase == "service.missing", "missing input diagnosis");
            check(!services.find<int>({"fahrenheit"}).hasValue(), "output visible without input");
            std::cout << step << " Pending " << deps[0].error->phase << " output=absent" << std::endl;
        };
        const auto active = [&](int expected) {
            app.drain().value();
            const auto state = instance.snapshot().value();
            check(state.state == InstanceState::Active, "expected Active");
            auto ref = services.find<int>({"fahrenheit"}).value();
            int actual = -1;
            ref.withService([&](int value) { actual = value; }).value();
            check(actual == expected, "incorrect reading");
            std::cout << "Active instance=" << state.instance.value() << " epoch=" << state.epoch
                      << " fahrenheit=" << actual << std::endl;
            return ref;
        };

        pending("initial");
        const auto other = app.publish({"celsius", 2}, std::make_shared<int>(100)).value();
        pending("wrong-major");
        const auto first = app.publish({"celsius"}, std::make_shared<int>(0)).value();
        const auto oldOutput = active(32);
        const auto before = instance.snapshot().value();
        app.withdraw(first).value();
        pending("withdrawn");
        checkStale(oldOutput);
        const auto second = app.publish({"celsius"}, std::make_shared<int>(20)).value();
        const auto newOutput = active(68);
        const auto after = instance.snapshot().value();
        check(before.instance == after.instance && after.epoch > before.epoch, "unexpected instance or epoch");
        checkStale(oldOutput);
        std::cout << "Old output rejected during absence and after recovery" << std::endl;

        const auto stop = instance.stop();
        app.drain().value();
        const auto receipt = stop.tryResult();
        check(receipt && receipt->hasValue() && receipt->value().quiescent &&
            receipt->value().errors.empty(), "stop incomplete");
        checkStale(newOutput);
        app.withdraw(second).value();
        app.withdraw(other).value();
        app.finish().value();
        std::cout << "Stop quiescent errors=0 finish=ok" << std::endl;
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << std::endl;
        return 1;
    }
}
