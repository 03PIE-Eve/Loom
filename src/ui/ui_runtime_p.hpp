/** @file ui_runtime_p.hpp
 * @brief 工作台启动时直接绑定共享 UI，保持业务扩展的受限依赖搜索。
 */
#pragma once

namespace plugin_runtime::ui::detail {
/** @brief 返回 UI 门面实际使用的 Core 身份，装配期间无需创建桌面或服务。 */
const void* uiCoreIdentity() noexcept;
}
