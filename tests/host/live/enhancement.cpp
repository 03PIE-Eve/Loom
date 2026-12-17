/** @file enhancement.cpp
 * @brief 仅增强包同时依赖两侧服务。任一侧退出时由内核撤销增强绑定。
 */
#include "document.hpp"
#include "enhancement.hpp"
#include "fixture.hpp"
#include "provider.hpp"

namespace plugin_runtime::sample {
module::QtServices services()
{
    return {{ServiceRequirement::of<Document>(documentKey), ServiceRequirement::of<Provider>(providerKey)},
            {ServiceOutput::of<Enhancement>(enhancementKey)}};
}

Task<void> activate(Context context)
{
    const auto document = context.consume<Document>(documentKey);
    const auto provider = context.consume<Provider>(providerKey);
    if (!document.hasValue()) return failedTask(document.error());
    if (!provider.hasValue()) return failedTask(provider.error());
    auto service = std::make_shared<Enhancement>();
    service->render = [editor = document.value(), capability = provider.value()] {
        QString result;
        editor.withService([&](const Document& current) { result = current.draft; }).value();
        capability.withService([&](const Provider& active) { result += "@" + QString::number(active.version()); }).value();
        return result;
    };
    const auto result = context.provide(enhancementKey, std::move(service));
    return result.hasValue() ? completedTask() : failedTask(result.error());
}
} // namespace plugin_runtime::sample
