/** @file live_update.hpp
 * @brief 通过已装配工作台公开的扩展操作入口验证业务包换版。
 */
#pragma once
namespace plugin_runtime::workbench {
class Workbench;
/** @brief 首个进程执行安装、更新及回退，第二个进程核对已确认版本。 */
void exerciseLiveUpdate(Workbench& host, bool reopened);
} // namespace plugin_runtime::workbench
