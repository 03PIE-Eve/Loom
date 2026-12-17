/** @file enhancement.hpp
 * @brief 增强服务每次调用均读取当前草稿和提供者响应。
 */
#pragma once
#include <plugin_runtime/service.hpp>
#include <QString>

namespace plugin_runtime::sample {
inline const ServiceKey enhancementKey{"sample.enhancement"};
/** @brief 格式化带有能力版本的实时文档预览。 */
struct Enhancement {
    std::function<QString()> render;
};
} // namespace plugin_runtime::sample
