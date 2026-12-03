/** @brief Check that the staged default modules match the Qt ABI of the installer build. */
#include "package_compatibility.hpp"
#include "product_profile.hpp"
#include <QCoreApplication>
#include <QSet>
#include <plugin_runtime/module/qt_manifest.hpp>
#include <iostream>

namespace {
int printFailure(const plugin_runtime::ErrorInfo& error)
{
    std::cerr << error.phase << ": " << error.message << '\n';
    return 1;
}
}

int main(int argc, char** argv)
{
    QCoreApplication application(argc, argv);
    const auto arguments = application.arguments();
    if (arguments.size() != 2) {
        std::cerr << "Usage: plugin_runtime_verify_installer_payload <staged-runtime-root>\n";
        return 2;
    }
    const auto root = QDir(arguments.at(1)).absolutePath();
    const auto profile = plugin_runtime::workbench::ProductProfile::read(root);
    if (!profile.hasValue()) return printFailure(profile.error());
    const auto logs = profile.value().logs();
    if (!logs.hasValue()) return printFailure(logs.error());
    const auto packages = profile.value().load(logs.value());
    if (!packages.hasValue()) return printFailure(packages.error());
    const auto contract = QStringLiteral(PLUGIN_RUNTIME_BUNDLE_CONTRACT);
    const auto& plugins = profile.value().plugins();
    for (std::size_t index = 0; index < plugins.size(); ++index) {
        const auto& slot = plugins[index];
        const auto& package = packages.value().at(static_cast<int>(index));
        if (package.workbenchContract != contract) {
            std::cerr << slot.role.toStdString() << ": package declares an incompatible workbench contract.\n";
            return 1;
        }
        const auto inspected = plugin_runtime::module::inspectQtModule(root.toStdString(), slot.manifest().toStdString());
        if (!inspected.hasValue()) {
            std::cerr << slot.role.toStdString() << ": ";
            return printFailure(inspected.error());
        }
        const auto& manifest = inspected.value().artifact.manifest();
        if (manifest.moduleId != slot.moduleId.toStdString() || manifest.moduleVersion != package.version.toStdString() ||
            manifest.plugins.size() != 1 || manifest.plugins.front() != slot.pluginId.toStdString() ||
            manifest.library != slot.library.toStdString() || manifest.sha256 != package.sha256.toStdString()) {
            std::cerr << slot.role.toStdString() << ": staged module differs from the verified package.\n";
            return 1;
        }
    }
    const auto defaults = profile.value().defaultExtensions();
    if (!defaults.hasValue()) return printFailure(defaults.error());
    QSet<QString> modules, pluginIds, locales;
    for (const auto& entry : defaults.value()) {
        const auto inspected = plugin_runtime::extensions::Catalog::preview(entry.archivePath);
        if (!inspected.hasValue()) return printFailure(inspected.error());
        const auto& package = inspected.value();
        if (package.packageHash != entry.sha256 || profile.value().reserves(package.moduleId, package.pluginId)) {
            std::cerr << "Distributed extension does not match the default extension profile.\n";
            return 1;
        }
        if (!plugin_runtime::workbench::supportsWorkbenchContract(package, contract)) {
            std::cerr << package.moduleId.toStdString() << ": distributed extension declares an incompatible workbench contract.\n";
            return 1;
        }
        const auto module = package.moduleId.toCaseFolded();
        const auto plugin = package.pluginId.toCaseFolded();
        const auto locale = package.locale.toCaseFolded();
        if (modules.contains(module) || (!plugin.isEmpty() && pluginIds.contains(plugin)) ||
            (!locale.isEmpty() && locales.contains(locale))) {
            std::cerr << package.moduleId.toStdString() << ": repeated distributed extension identity or locale.\n";
            return 1;
        }
        modules.insert(module);
        if (!plugin.isEmpty()) pluginIds.insert(plugin);
        if (!locale.isEmpty()) locales.insert(locale);
    }
    return 0;
}
