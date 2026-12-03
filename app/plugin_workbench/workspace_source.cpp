/** @file workspace_source.cpp
 * @brief 复用 Loader 的文件及 YAML 语义并检查产品保留身份。
 */
#include "workspace_source.hpp"
#include "product_profile.hpp"

namespace plugin_runtime::workbench {
loader::YamlLimits workspaceYamlLimits()
{
    loader::YamlLimits limits;
    limits.maximumInputBytes = loader::ConfigurationFileLimits{}.maximumBytes;
    return limits;
}

Result<WorkspaceSource> readWorkspaceSource(const QDir& directory, std::string initial)
{
    using Output = Result<WorkspaceSource>;
    auto disk = loader::readConfigurationFile(directory.absoluteFilePath("session.yaml"));
    if (!disk.hasValue()) return Output::failure(disk.error());
    if (disk.value().version.exists) initial = disk.value().text;
    auto target = loader::parseConfiguration(initial, workspaceYamlLimits());
    if (!target.hasValue()) return Output::failure(target.error());
    return Output::success({std::move(disk).value(), std::move(initial), std::move(target).value()});
}

Result<void> checkWorkspaceIdentities(const loader::ParsedConfiguration& target, const ProductProfile* profile)
{
    for (const auto& entry : target.structure().entries()) {
        const auto plugin = QString::fromStdString(entry.second.plugin);
        if ((profile && profile->reserves({}, plugin)) || extensions::isReservedIdentity({}, plugin)) {
            auto error = makeError(ErrorCode::ConfigInvalid, "System plugins cannot be managed through session.yaml.");
            error.phase = "WORKBENCH_RESERVED_PLUGIN";
            return Result<void>::failure(std::move(error));
        }
    }
    return Result<void>::success();
}
}
