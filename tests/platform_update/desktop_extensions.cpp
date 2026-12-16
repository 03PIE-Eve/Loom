/** @file desktop_extensions.cpp
 * @brief 验证桌面订阅在管理器停用、重挂和宿主退出后不会访问过期控制入口。
 */
#include "desktop_extensions.hpp"
#include <iostream>
#include <stdexcept>

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::workbench;

/** @brief 在发布构建中也保留断言。 */
void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

/** @brief 以不同名称和独立的弱订阅区分两代提供者。 */
ExtensionControlsHandle controls(const QString& name, std::weak_ptr<std::function<void()>>& subscription)
{
    auto endpoint = std::make_shared<ui::ExtensionControls>();
    endpoint->list = [name] {
        ui::ExtensionItem value;
        value.name = name;
        return Result<std::vector<ui::ExtensionItem>>::success({std::move(value)});
    };
    endpoint->observe = [&subscription](std::function<void()> callback) -> std::shared_ptr<void> {
        const auto token = std::make_shared<std::function<void()>>(std::move(callback));
        subscription = token;
        return token;
    };
    return endpoint;
}

/** @brief 管理器离线时同步和异步调用均应明确失败，原订阅在恢复时只收到一次通知。 */
void exercise()
{
    DesktopBootstrap bootstrap;
    auto bridge = std::make_shared<DesktopExtensions>();
    bridge->attach(bootstrap);
    const auto proxy = bootstrap.extensions;
    require(proxy && !proxy->list().hasValue(), "Manager was available before binding.");
    require(!bootstrap.extensionSession().hasValue(), "Session was available before binding.");
    const auto preview = proxy->preview("package").tryResult();
    require(preview && !preview->hasValue() && preview->error().code == ErrorCode::DependencyMissing,
            "Offline preview did not fail immediately.");
    int changes = 0;
    auto token = proxy->observe([&] { ++changes; });
    std::weak_ptr<std::function<void()>> observer;
    bridge->bind(controls("first", observer), {});
    require(changes == 1 && proxy->list().value().front().name == "first" && !observer.expired(),
            "Initial provider did not reach the desktop.");
    (*observer.lock())();
    require(changes == 2, "Manager state change missed.");
    bridge->bind({}, {});
    require(changes == 3 && observer.expired() && !proxy->list().hasValue(), "Previous binding leaked.");
    bridge->bind(controls("next", observer), {});
    require(changes == 4 && proxy->list().value().front().name == "next", "Original observer did not recover.");
    token.reset();
    (*observer.lock())();
    require(changes == 4, "Closed desktop received a notification.");
    bridge.reset();
    require(observer.expired() && !proxy->list().hasValue(), "Retained proxy kept the manager alive.");
}
} // namespace

/** @brief 无窗口、无网络，仅验证代理所有权。 */
int main()
{
    try { exercise(); return 0; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
