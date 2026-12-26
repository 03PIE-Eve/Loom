/** @file check.hpp
 * @brief 在真实 Qt 事件循环中等待结算，保留错误阶段与失败断言。
 */
#pragma once
#include <plugin_runtime/kernel.hpp>
#include <plugin_runtime/composition.hpp>
#include <map>
#include <functional>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>
#include <iostream>
#include <stdexcept>

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(std::string(__FILE__) + ":" + \
    std::to_string(__LINE__) + " " #expr); } while (false)

namespace pilot {
using namespace plugin_runtime;
/** @brief 独立故障包的版本。声明状态交接的服务必须同时提供导入失败包。 */
struct FailureVersions {
    const char* activation;
    const char* restore = nullptr;
};

/** @brief 只在任务尚未结束时推进调度器，避免丢失同步拒绝。 */
template<class T> auto settled(const Task<T>& task)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!task.isReady()) {
        CHECK(elapsed.elapsed() < 30000);
        QEventLoop loop;
        QTimer::singleShot(5, &loop, &QEventLoop::quit);
        loop.exec();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    auto result = task.tryResult();
    CHECK(result);
    return result;
}

/** @brief 只接受真正成功的终态，不以提交动作代替验收。 */
template<class T> auto completed(const Task<T>& task)
{
    const auto result = settled(task);
    if (!result->hasValue()) throw std::runtime_error(result->error().phase + " " + result->error().message);
    return result;
}

/** @brief 等待异步重新连接。超时时保留期待的目标，不能把排队成功误报为已连接。 */
template<class Ready> void until(Ready ready, const char* operation)
{
    QElapsedTimer timer;
    timer.start();
    while (!ready()) {
        if (timer.elapsed() > 10000) throw std::runtime_error(operation);
        QEventLoop loop;
        QTimer::singleShot(5, &loop, &QEventLoop::quit);
        loop.exec();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

/** @brief 先保留本代引用，完成换版或回退后必须无法再进入旧服务。 */
template<class Port> auto checkRetired(Kernel& kernel, ServiceKey key)
{
    const auto ref = kernel.services().find<Port>(key).value();
    CHECK(ref.withService([](Port&) {}).hasValue());
    return [ref] { CHECK(!ref.withService([](Port&) {}).hasValue()); };
}

/** @brief 通过受管根装配测试方，每轮必须完成激活再继续。 */
inline void mount(Kernel& kernel, const std::string& id, Runtime::Activate activate,
                  std::vector<ServiceOutput> outputs = {})
{
    auto runtime = kernel.registerPlugin(id, std::move(activate), {}, std::move(outputs)).value();
    completed(kernel.mount(runtime).value().whenActiveAfter());
}

/** @brief 业务夹具声明端口及最少真实订阅数。中继服务的提供者随连接原地重新激活。 */
struct Expected {
    ServiceKey key;
    size_t minimum;
    bool relay = false;
};
} // namespace pilot
