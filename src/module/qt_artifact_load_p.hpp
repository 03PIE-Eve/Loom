/** @file qt_artifact_load_p.hpp
 * @brief Verify an artifact selected by the composition root before mapping its Qt module.
 */
#pragma once
#include <plugin_runtime/module/qt_module.hpp>
#include <QString>

namespace plugin_runtime::module::detail {
struct BundledQtModule {
    std::string manifestPath; // Relative to the application directory.
    std::string libraryName;  // DLL basename alongside the manifest.
    std::string moduleId;
    std::string pluginId;
    std::string version;
    std::string sha256;
};

Result<ModuleLoadReport> loadBundledQtModule(const BundledQtModule& expected, const QString& overlayRoot = {});
/** Match catalogue identity and digest against the held file before any external code runs. */
Result<ModuleLoadReport> loadInstalledQtModule(const std::string& root, const std::string& moduleId,
    const std::string& pluginId, const std::string& digest);
/** @brief 映射前比对受保护制品的名称、版本、摘要和前代，禁止以候选覆盖当前登记。 */
Result<ModuleLoadReport> stageInstalledQtModule(const std::string& root, const std::string& moduleId,
    const std::string& pluginId, const std::string& version, const std::string& digest, GenerationId predecessor);
} // namespace plugin_runtime::module::detail
