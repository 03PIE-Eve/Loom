/** @file config_cell.hpp
 * @brief 定义本代配置的值快照和原位更新的类型化读取入口。
 */
#pragma once
#include <plugin_runtime/result.hpp>
#include <functional>
#include <memory>

namespace plugin_runtime {
class Context;

/** @brief 一次调用取得的生效配置副本，修订与正文属于同一次提交。 */
struct RunningConfig {
    ConfigRevision revision;
    std::string config;
};

namespace detail {
struct ConfigBinding;
using ConfigValue = std::shared_ptr<void>;
using ConfigPrepare = std::function<Result<ConfigValue>(const void*, const std::string&, const std::string&)>;
/** @brief 从实际绑定核对代次与业务准入，不延长实例寿命。 */
ConfigValue readConfig(const std::weak_ptr<ConfigBinding>& binding);
} // namespace detail

/** @brief 访问本代运行值。每次调用只取一次，已取得的值不会被下一次配置提交替换。 */
template<class T> class ConfigCell final {
public:
    /** @brief 从当前值、原配置和目标配置构造独立候选。 */
    using Prepare = std::function<Result<T>(const T&, const std::string&, const std::string&)>;
    /** @brief owner 线程在业务有效时读取。过期、冻结、错误线程均返回空指针。 */
    std::shared_ptr<T> read() const
    {
        return std::static_pointer_cast<T>(detail::readConfig(binding_));
    }

private:
    friend class Context;
    /** @brief 仅由本代 Context 交付已登记的同类型绑定。 */
    explicit ConfigCell(std::weak_ptr<detail::ConfigBinding> binding) : binding_(std::move(binding)) {}
    std::weak_ptr<detail::ConfigBinding> binding_;
};
} // namespace plugin_runtime
