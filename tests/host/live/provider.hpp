/** @file provider.hpp
 * @brief 提供者仅定义可选服务，不引用文档包。
 */
#pragma once
#include <plugin_runtime/service.hpp>

namespace plugin_runtime::sample {
inline const ServiceKey providerKey{"sample.provider"};
/** @brief 由实际工厂返回能力版本，允许在测试中单次拒绝同代重建。 */
struct Provider {
    std::function<int()> version;
    std::function<void()> rejectNext;
};
} // namespace plugin_runtime::sample
