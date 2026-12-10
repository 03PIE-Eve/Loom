/** @file workspace_extension_contract.hpp
 * @brief Product-private service boundary for assembling the extension manager and its workspace.
 */
#pragma once
#include "default_extensions.hpp"
#include "desktop_run_log.hpp"
#include "workbench_service_keys.hpp"
#include <plugin_runtime/extensions/catalog.hpp>
#include <plugin_runtime/loader/kernel_driver.hpp>
#include <plugin_runtime/qt/scheduler.hpp>
#include <plugin_runtime/ui/extensions.hpp>
#include <plugin_runtime/ui/localization.hpp>
#include <QVector>

namespace plugin_runtime::loader { class ConfigurationSession; }
namespace plugin_runtime::workbench {
inline constexpr char workspaceInputsKey[] = "workbench.host.extensions.inputs.v6";
inline constexpr char workspaceSessionKey[] = "workbench.host.extensions.session.v3";
inline constexpr char workspaceDataUninstallKey[] = "workbench.host.extensions.data-uninstall.v1";

/** Optional host-owned access to verified packaged Qt factory callbacks. */
struct WorkspacePluginDataUninstall {
    std::function<Result<bool>(const extensions::Package&)> canDeleteLocalData;
    std::function<Result<void>(const extensions::Package&, const QStringList&)> deleteLocalData;
};

struct LoadedWorkspaceRuntime {
    Runtime runtime;
    ui::ExtensionOutputSource source;
};

struct PlatformUpdateSetup {
    QString installerPath;
    QString sha256;
    QString version;
};

struct PlatformReleaseSource {
    extensions::UpdateSource source;
    QString productId;
};

struct BundledUpdateSetup {
    QString moduleId, packagePath, sha256, installedHash;
    extensions::UpdateSource source;
    QString workbenchVersion, workbenchContract;
};

struct WorkspaceInputs {
    std::weak_ptr<Kernel> kernel;
    std::shared_ptr<qt::QtScheduler> scheduler;
    std::function<bool()> closing;
    std::function<QString()> selected;
    std::function<Result<QString>()> requested;
    std::function<Result<void>(QString)> select;
    std::function<Result<void>()> restart;
    /** Registration runs in the host's process-wide module catalog. */
    std::function<Result<LoadedWorkspaceRuntime>(const extensions::Package&, extensions::ExtensionSource)> loadQt;
    QVector<extensions::Package> bundled;
    QString platformVersion;
    std::optional<PlatformReleaseSource> platformReleaseSource;
    std::function<Result<void>(const PlatformUpdateSetup&)> installPlatformUpdate;
    std::function<QString()> platformUpdateResult;
    std::function<Result<void>(const BundledUpdateSetup&)> stageBundledUpdate;
    QString workbenchContract;
    QVector<DefaultExtension> defaultExtensions;
    QString githubOAuthClientId;
};

class WorkspaceExtensionSession {
public:
    virtual ~WorkspaceExtensionSession() = default;
    virtual std::shared_ptr<ui::ExtensionControls> controls() const = 0;
    virtual Result<QVector<extensions::Package>> installed() const = 0;
    virtual Result<extensions::Language> selectedLanguage() const = 0;
    virtual std::vector<RuntimeId> prepare(const loader::ParsedConfiguration& target,
                                           const std::optional<extensions::Package>& developer) = 0;
    virtual std::shared_ptr<loader::KernelReconcileDriver> driver() const = 0;
    virtual void bindSession(std::shared_ptr<loader::ConfigurationSession> session) = 0;
    virtual void setActiveDesktop(const extensions::Package& package) = 0;
    virtual void setActiveLanguage(extensions::Language language) = 0;
};

inline module::QtPlugin workspaceExtensionsContract()
{
    return {workspaceExtensionsId,
        {ServiceRequirement::of<WorkspaceInputs>({workspaceInputsKey})},
        {ServiceOutput::of<ExtensionControlsHandle>({extensionsService}),
         ServiceOutput::of<WorkspaceExtensionSession>({workspaceSessionKey}),
         ServiceOutput::of<ui::LocalizationService>({ui::localizationService})}};
}
}
