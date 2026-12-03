/** @file state_wire_p.hpp
 * @brief 两后端共用的有界纯值边界；调用方必须先建立真实 Call/对象存活屏障。
 */
#pragma once
#include <plugin_runtime/migration_state.hpp>
#include <plugin_runtime_abi/state.h>
#include <functional>
#include <optional>

namespace plugin_runtime::module::detail {
Result<PluginRuntimeStateApiV1> queryStateApi(PluginRuntimeQueryStateFnV1);
Result<PluginRuntimeStateSchemaV1> encodeStateSchema(const StateSchema&);
Result<std::optional<StateSchema>> readStateSchema(const std::function<PluginRuntimeStatus(PluginRuntimeStateSchemaV1*)>&);
Result<std::string> readStateJson(const std::function<PluginRuntimeStatus(PluginRuntimeStateBufferV1*)>&);
Result<void> stateStatus(PluginRuntimeStatus);
} // namespace plugin_runtime::module::detail
