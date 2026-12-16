/** @file staged_desktop_lifecycle.hpp
 * @brief 已装配工作台的桌面及服务生命周期验收入口。
 */
#pragma once
namespace plugin_runtime::workbench {
class Workbench;
/** @brief 在确认后的同一会话上验证上层插件退出、后台任务和无托盘恢复。 */
void exerciseDesktopLifecycle(Workbench& host);
}
