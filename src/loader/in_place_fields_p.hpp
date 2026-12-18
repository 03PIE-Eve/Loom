/** @file in_place_fields_p.hpp
 * @brief 按定义目录的字段许可比较两份已校验配置，不向驱动暴露解析节点。
 */
#pragma once
#include <string>
#include <vector>

namespace plugin_runtime::loader::detail {
/** @brief 仅当两个规范 JSON 对象的所有差异均在许可的顶层字段内时返回真。 */
bool onlyInPlaceFieldsChanged(const std::string& before, const std::string& after,
                              const std::vector<std::string>& fields);
} // namespace plugin_runtime::loader::detail
