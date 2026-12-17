/** @file definitions.cpp
 * @brief 规范化完整定义，保持 schema/来源/实际工厂为同一只读拥有单元。
 */
#include "definitions_p.hpp"
#include "module_catalog_p.hpp"
#include <algorithm>
#include <set>

namespace plugin_runtime::loader {
namespace {
ErrorInfo error(const char* message)
{
    auto value = makeError(ErrorCode::ConfigInvalid, message);
    value.phase = "loader.definitions";
    return value;
}
bool satisfies(const InjectSpec& spec, const ServiceRequirement& requirement)
{
    return spec.name == requirement.key.name && spec.major == requirement.key.interfaceMajor &&
           spec.minimumMinor >= requirement.minimumMinor &&
           std::all_of(requirement.capabilities.begin(), requirement.capabilities.end(), [&](const auto& cap) {
               return std::find(spec.capabilities.begin(), spec.capabilities.end(), cap) != spec.capabilities.end();
           });
}
/** @brief 配置先统一规范化，再用同一组条目核对工厂和可选依赖。 */
Result<std::shared_ptr<const detail::DefinitionsData>> prepare(std::vector<ConfiguredPlugin> plugins)
{
    using Output = Result<std::shared_ptr<const detail::DefinitionsData>>;
    std::vector<PluginDefinition> definitions;
    for (const auto& plugin : plugins)
        definitions.push_back(plugin.configuration);
    auto checked = detail::normalizeDefinitions(std::move(definitions));
    if (!checked.hasValue())
        return Output::failure(checked.error());
    auto data = std::make_shared<detail::DefinitionsData>();
    data->identity = std::make_shared<const detail::DefinitionIdentity>();
    for (auto& plugin : plugins) {
        const auto id = plugin.configuration.id;
        if (!plugin.runtime.id().valid())
            return Output::failure(error("invalid or moved runtime definition"));
        auto& fields = plugin.inPlaceFields;
        std::sort(fields.begin(), fields.end());
        if ((!fields.empty() && fields.front().empty()) || std::adjacent_find(fields.begin(), fields.end()) != fields.end())
            return Output::failure(error("empty or duplicate in-place configuration field"));
        plugin.configuration = std::move(checked.value().at(id));
        std::set<std::pair<std::string, std::uint32_t>> known;
        for (const auto& requirement : plugin.runtime.requirements())
            known.emplace(requirement.key.name, requirement.key.interfaceMajor);
        for (const auto& optional : plugin.configurableInject) {
            std::set<std::string> capabilities;
            if (optional.key.name.empty() || optional.key.interfaceMajor == 0 || !optional.key.realm.valid() ||
                optional.type == typeid(void) || !known.emplace(optional.key.name, optional.key.interfaceMajor).second)
                return Output::failure(error("invalid, duplicate or fixed configurable inject interface"));
            for (const auto& cap : optional.capabilities)
                if (cap.empty() || !capabilities.insert(cap).second)
                    return Output::failure(error("invalid configurable inject capabilities"));
        }
        const auto& inject = plugin.configuration.requiredInject;
        for (const auto& fixed : plugin.runtime.requirements())
            if (std::none_of(inject.begin(), inject.end(),
                             [&](const auto& spec) { return satisfies(spec, fixed); }))
                return Output::failure(error("schema weakens fixed runtime requirements"));
        for (const auto& spec : inject) {
            bool typed = false;
            const std::vector<ServiceRequirement>* lists[] = {&plugin.runtime.requirements(),
                                                              &plugin.configurableInject};
            for (const auto* contracts : lists)
                for (const auto& requirement : *contracts)
                    if (satisfies(spec, requirement))
                        typed = true;
            if (!typed)
                return Output::failure(error("schema requirement has no compatible typed runtime contract"));
        }
        data->modules.emplace(id, plugin.configuration.module);
        data->entries.emplace(id, std::make_shared<const ConfiguredPlugin>(std::move(plugin)));
    }
    return Output::success(std::move(data));
}
} // namespace
Result<std::shared_ptr<const ConfigurationDefinitions>>
ConfigurationDefinitions::create(std::vector<ConfiguredPlugin> plugins)
{
    using Output = Result<std::shared_ptr<const ConfigurationDefinitions>>;
    auto data = prepare(std::move(plugins));
    if (!data.hasValue())
        return Output::failure(data.error());
    return Output::success(
        std::shared_ptr<const ConfigurationDefinitions>(new ConfigurationDefinitions(std::move(data).value())));
}
Result<std::shared_ptr<const ConfigurationDefinitions>>
ConfigurationDefinitions::replacing(std::vector<ConfiguredPlugin> plugins) const
{
    using Output = Result<std::shared_ptr<const ConfigurationDefinitions>>;
    const auto base = data_;
    if (plugins.empty())
        return Output::failure(error("replacement requires at least one plugin"));
    std::set<std::string> changed;
    for (const auto& plugin : plugins)
        if (!base->entries.count(plugin.configuration.id) || !changed.insert(plugin.configuration.id).second)
            return Output::failure(error("replacement contains an unknown or duplicate plugin"));
    auto updates = prepare(std::move(plugins));
    if (!updates.hasValue())
        return Output::failure(updates.error());
    auto next = std::make_shared<detail::DefinitionsData>();
    next->entries = base->entries;
    next->modules = base->modules;
    next->identity = std::make_shared<const detail::DefinitionIdentity>(*base->identity);
    for (const auto& entry : updates.value()->entries) {
        next->entries.insert_or_assign(entry.first, entry.second);
        next->modules.insert_or_assign(entry.first, entry.second->configuration.module);
    }
    auto modules = detail::checkModuleCatalog(next->modules);
    if (!modules.hasValue())
        return Output::failure(modules.error());
    return Output::success(
        std::shared_ptr<const ConfigurationDefinitions>(new ConfigurationDefinitions(std::move(next))));
}
Result<ValidatedCandidate> ConfigurationDefinitions::validate(ParsedConfiguration source) const
{
    const auto data = data_;
    std::vector<PluginDefinition> definitions;
    for (const auto& entry : data->entries)
        definitions.push_back(entry.second->configuration);
    for (const auto& missing : data->identity->unavailable)
        if (!data->entries.count(missing.first))
            definitions.push_back({missing.first, {}, [](const std::string&) { return Result<void>::success(); },
                                   missing.second});
    auto result = validateCandidate(std::move(source), std::move(definitions));
    if (result.hasValue())
        result.value().definitions_ = data->identity;
    return result;
}
bool ConfigurationDefinitions::owns(const ValidatedCandidate& candidate) const noexcept
{
    return data_->identity == candidate.definitions_;
}
bool ValidatedCandidate::pluginUnavailable(const std::string& plugin) const
{
    return definitions_ && definitions_->unavailable.count(plugin);
}
std::vector<std::string> ConfigurationDefinitions::plugins() const
{
    std::vector<std::string> result;
    for (const auto& entry : data_->entries)
        if (!data_->identity->unavailable.count(entry.first))
            result.push_back(entry.first);
    return result;
}
Result<PluginModule> ConfigurationDefinitions::module(const std::string& plugin) const
{
    const auto at = data_->entries.find(plugin);
    return at == data_->entries.end() || data_->identity->unavailable.count(plugin)
               ? Result<PluginModule>::failure(error("unavailable plugin definition"))
                                      : Result<PluginModule>::success(at->second->configuration.module);
}
} // namespace plugin_runtime::loader
