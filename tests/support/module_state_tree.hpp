/** @file module_state_tree.hpp
 * @brief 预约入口只依赖非模板分派，状态树模板由独立翻译单元实例化。
 */
#pragma once
#include <memory>

class QString;
struct Scene;
namespace plugin_runtime {
class Runtime;
class IScheduler;
class Kernel;
} // namespace plugin_runtime
bool operationStateTreeCase(Scene&, const plugin_runtime::Runtime& old, const plugin_runtime::Runtime& next,
                            const std::shared_ptr<plugin_runtime::IScheduler>& scheduler,
                            const std::shared_ptr<plugin_runtime::Kernel>& kernel, const QString& mode);
