/** @file kernel_definition.hpp
 * @brief 为关注实例调度的测试提供与真实工厂固定依赖一致的配置定义。
 */
#pragma once
#include <plugin_runtime/loader/definitions.hpp>

namespace plugin_runtime::testing {
/** @brief 允许任意已解析配置值，保留工厂的类型、版本和能力要求。 */
inline loader::ConfiguredPlugin kernelDefinition(std::string name, const Runtime& runtime)
{
    std::vector<loader::InjectSpec> required;
    for (const auto& need : runtime.requirements())
        required.push_back({need.key.name, need.key.interfaceMajor, need.minimumMinor, need.capabilities});
    return {{std::move(name), std::move(required), [](const std::string&) { return Result<void>::success(); }}, runtime};
}
} // namespace plugin_runtime::testing
