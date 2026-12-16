/** @file legacy_preferences_p.hpp
 * @brief 冻结 1.x 平台卸载器曾承诺清理的插件偏好。新增业务数据归插件自行管理。
 *
 * 仅用户明确选择清理平台配置时使用。表项为固定名称，禁止由包或用户配置扩展。
 * 历史数据库、归属记录和位置偏好所指向的目录均不属于此表。
 */
#pragma once

namespace plugin_runtime::workbench::legacy_preferences {
inline constexpr const char* files[]{"loom-ai-model.json", "loom-ai-ui.json", "loom-ai-session.json"};
inline constexpr char sessionProfiles[] = "loom-ai-session";
inline constexpr char combinedProfiles[] = "loom-ai";
inline constexpr char location[] = "history-location.ini";
inline constexpr char history[] = "history";
inline constexpr char models[] = "models.ini";
}
