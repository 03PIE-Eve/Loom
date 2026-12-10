/** @file qt_module.hpp
 * @brief Map a selected workspace extension after verifying its identity and digest.
 */
#pragma once
#include <plugin_runtime/extensions/catalog.hpp>
#include <plugin_runtime/module/qt_module.hpp>
#include <QString>

namespace plugin_runtime::extensions {
Result<module::ModuleLoadReport> loadQtExtension(const QString& manifestPath, const QString& moduleId,
    const QString& pluginId, const QString& digest, ExtensionSource source = ExtensionSource::InstalledPackage);
/** Read the factory's optional data uninstall advertisement without mapping or running the extension. */
Result<bool> advertisesQtExtensionDataUninstall(const QString& manifestPath, const QString& moduleId,
    const QString& pluginId, const QString& digest);
}
