/** @file fixture.hpp
 * @brief 三个独立包只共用 Qt 工厂封装，声明和实例行为由各自的编译单元提供。
 */
#pragma once
#include <plugin_runtime/module/qt_plugin.hpp>

namespace plugin_runtime::sample {
/** @brief 返回当前 DLL 的固定依赖与输出。 */
module::QtServices services();
/** @brief 每代实例在所属上下文里发布自己的服务。 */
Task<void> activate(Context context);
} // namespace plugin_runtime::sample
