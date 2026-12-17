/** @file provider.cpp
 * @brief 三个版本共享相同服务契约。C 在暂存输出后拒绝激活，验证不会提前暴露新服务。
 */
#include "fixture.hpp"
#include "provider.hpp"
#include <QCoreApplication>
#include <QVariant>

namespace plugin_runtime::sample {
namespace {
bool rejectNextActivation = false;
}

module::QtServices services() { return {{}, {ServiceOutput::of<Provider>(providerKey)}}; }

Task<void> activate(Context context)
{
    auto* app = QCoreApplication::instance();
    constexpr auto trace = "loom.test.live.activations";
    app->setProperty(trace, app->property(trace).toString() + QString::number(LIVE_VERSION));
    auto service = std::make_shared<Provider>();
    service->version = [] { return LIVE_VERSION; };
    service->rejectNext = [] { rejectNextActivation = true; };
    const auto result = context.provide(providerKey, std::move(service));
    if (!result.hasValue()) return failedTask(result.error());
    if (std::exchange(rejectNextActivation, false) || LIVE_VERSION == 3)
        return failedTask(makeError(ErrorCode::ActivationFailed, "provider rejected activation"));
    return completedTask();
}
} // namespace plugin_runtime::sample
