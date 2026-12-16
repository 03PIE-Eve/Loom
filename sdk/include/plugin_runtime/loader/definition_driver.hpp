/** @file definition_driver.hpp
 * @brief 配置会话与实际驱动共用定义目录，不另外维护 schema 副本。
 */
#pragma once
#include <plugin_runtime/loader/coordinator.hpp>
#include <plugin_runtime/loader/definitions.hpp>

namespace plugin_runtime::loader {
/** @brief 提供会话校验和实际执行所共用的不可变定义来源。 */
class IConfiguredReconcileDriver : public IReconcileDriver {
public:
    /** @brief owner 读取当前目录，目录不可用时拒绝接受目标。 */
    virtual std::shared_ptr<const ConfigurationDefinitions> configurationDefinitions() const = 0;
};
} // namespace plugin_runtime::loader
