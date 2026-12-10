#include "package_p.hpp"
#include <plugin_runtime/extensions/qt_module.hpp>
#include "qt_artifact_load_p.hpp"
#include <QFileInfo>
#include <plugin_runtime/module/qt_manifest.hpp>

namespace plugin_runtime::extensions {
namespace {
Result<QString> extensionRoot(const QString& manifestPath, const QString& moduleId, const QString& pluginId,
                              ExtensionSource source)
{
    if (isReservedIdentity(moduleId, pluginId, source))
        return Result<QString>::failure(detail::validationError("package.thisIdentityBelongsToThePlatform", ErrorCode::AbiMismatch));
    const QFileInfo manifest(manifestPath);
    if (manifest.fileName() != QStringLiteral("module.json"))
        return Result<QString>::failure(detail::validationError("package.invalidManifestPath"));
    return Result<QString>::success(manifest.absolutePath());
}
} // namespace

Result<module::ModuleLoadReport> loadQtExtension(const QString& manifestPath, const QString& moduleId,
    const QString& pluginId, const QString& digest, ExtensionSource source)
{
    using Output = Result<module::ModuleLoadReport>;
    const auto root = extensionRoot(manifestPath, moduleId, pluginId, source);
    if (!root.hasValue()) return Output::failure(root.error());
    return module::detail::loadInstalledQtModule(root.value().toStdString(), moduleId.toStdString(),
        pluginId.toStdString(), digest.toStdString());
}

Result<bool> advertisesQtExtensionDataUninstall(const QString& manifestPath, const QString& moduleId,
    const QString& pluginId, const QString& digest)
{
    using Output = Result<bool>;
    const auto root = extensionRoot(manifestPath, moduleId, pluginId, ExtensionSource::InstalledPackage);
    if (!root.hasValue()) return Output::failure(root.error());
    const auto inspected = module::inspectQtModule(root.value().toStdString(), "module.json");
    if (!inspected.hasValue()) return Output::failure(inspected.error());
    const auto& identity = inspected.value().artifact.manifest();
    return Output::success(identity.moduleId == moduleId.toStdString() && identity.plugins.size() == 1 &&
        identity.plugins.front() == pluginId.toStdString() && identity.sha256 == digest.toStdString() &&
        inspected.value().advertisesDataUninstall);
}
}
