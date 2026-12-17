/** @file origin.hpp
 * @brief 普通插件只读查询本次调用的工作区来源，无需链接加载器。
 */
#pragma once
#include <plugin_runtime/identity.hpp>
#include <functional>
#include <optional>
#include <string>

namespace plugin_runtime {
class Context;
namespace module {
/** @brief 实际后端工厂的来源历史值；不含工厂引用，也不授予创建或换代权限。 */
struct ModuleRuntimeOrigin {
    RuntimeId runtime;
    GenerationId generation;
    std::string moduleId;
    std::string pluginId;
};

inline constexpr char workspaceOriginService[] = "workspace.origin";
/** @brief 在宿主线程按有效上下文查询当前已安装的工作区插件。无可验证来源时返回空值。 */
using OriginLookup = std::function<std::optional<ModuleRuntimeOrigin>(const Context&)>;
} // namespace module
} // namespace plugin_runtime
