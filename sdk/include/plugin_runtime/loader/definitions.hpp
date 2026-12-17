/** @file definitions.hpp
 * @brief schema、模块来源和实际 Runtime 的同一不可变定义目录。
 */
#pragma once
#include <plugin_runtime/instance.hpp>
#include <plugin_runtime/loader/yaml.hpp>
#include <memory>

namespace plugin_runtime::loader {
namespace detail {
struct DefinitionsData;
struct KernelDriverControl;
struct DriverCommitAccess;
} // namespace detail
/** @brief 完整宿主定义；schema 必需依赖不能削弱 Runtime，额外接口须有类型化契约。 */
struct ConfiguredPlugin {
    PluginDefinition configuration;
    Runtime runtime;
    std::vector<ServiceRequirement> configurableInject{};
    std::function<Result<void>()> available{};
    std::size_t maximumDependencies = 0;
    /** @brief 允许本代绑定值原位替换的 config 顶层字段。空列表、未绑定或混合变更均按普通更新处理。 */
    std::vector<std::string> inPlaceFields{};
};
/** @brief 创建后不修改。不同目录即使内容相同也不是同一次定义校验的权限来源。 */
class ConfigurationDefinitions {
public:
    /** @brief 统一校验配置、工厂与类型契约。每次创建的目录拥有独立来源身份。 */
    static Result<std::shared_ptr<const ConfigurationDefinitions>> create(std::vector<ConfiguredPlugin> plugins);
    /** @brief 以完整新定义替换已知项，返回新的校验来源；原目录不变，未改项共享同一不可变节点。 */
    Result<std::shared_ptr<const ConfigurationDefinitions>> replacing(std::vector<ConfiguredPlugin> plugins) const;
    ConfigurationDefinitions(const ConfigurationDefinitions&) = delete;
    ConfigurationDefinitions& operator=(const ConfigurationDefinitions&) = delete;
    Result<ValidatedCandidate> validate(ParsedConfiguration source) const;
    bool owns(const ValidatedCandidate& candidate) const noexcept;
    std::vector<std::string> plugins() const;
    Result<PluginModule> module(const std::string& plugin) const;

private:
    friend class KernelReconcileDriver;
    friend struct detail::KernelDriverControl;
    friend struct detail::DriverCommitAccess;
    explicit ConfigurationDefinitions(std::shared_ptr<const detail::DefinitionsData> data) : data_(std::move(data)) {}
    std::shared_ptr<const detail::DefinitionsData> data_;
};
} // namespace plugin_runtime::loader
