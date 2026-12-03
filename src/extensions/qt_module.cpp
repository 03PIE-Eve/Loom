#include "package_p.hpp"
#include <plugin_runtime/extensions/qt_module.hpp>
#include "qt_artifact_load_p.hpp"
#include <QFileInfo>

namespace plugin_runtime::extensions {
Result<module::ModuleLoadReport> loadQtExtension(const QString& manifestPath, const QString& moduleId,
    const QString& pluginId, const QString& digest, ExtensionSource source)
{
    using Output = Result<module::ModuleLoadReport>;
    if (isReservedIdentity(moduleId, pluginId, source))
        return Output::failure(detail::validationError("package.thisIdentityBelongsToThePlatform", ErrorCode::AbiMismatch));
    const QFileInfo manifest(manifestPath);
    if (manifest.fileName() != QStringLiteral("module.json"))
        return Output::failure(detail::validationError("package.invalidManifestPath"));
    return module::detail::loadInstalledQtModule(manifest.absolutePath().toStdString(), moduleId.toStdString(),
        pluginId.toStdString(), digest.toStdString());
}
}
