/** @file workbench.cpp
 * @brief 装配工作区的模块、配置会话与 UI 服务，协调保存和关闭。
 */
#include "workbench.hpp"
#include "distribution_identity.hpp"
#include "platform_update.hpp"
#include "workspace_extension_contract.hpp"
#include "startup_result.hpp"
#include "qt_artifact_load_p.hpp"
#include "desktop_text.hpp"
#include "product_profile.hpp"
#include "package_p.hpp"
#include "session_close_p.hpp"
#include "workspace_source.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocale>
#include <QStandardPaths>
#include <QTimer>
#include <algorithm>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <plugin_runtime/extensions/qt_module.hpp>
#include <plugin_runtime/loader/kernel_driver.hpp>
#include <plugin_runtime/loader/qt_store.hpp>
#include <plugin_runtime/loader/yaml.hpp>
#include <plugin_runtime/module/qt_manifest.hpp>
#include <plugin_runtime/module/qt_module.hpp>

namespace plugin_runtime::workbench {
namespace {
Result<module::ModuleLoadReport> loadProductModule(const ProductPlugin& slot, const extensions::Package& package)
{
    if (package.workbenchContract != QStringLiteral(PLUGIN_RUNTIME_BUNDLE_CONTRACT))
        return Result<module::ModuleLoadReport>::failure(makeError(ErrorCode::AbiMismatch, "Bundled workbench contract is incompatible."));
    module::detail::BundledQtModule manifest{slot.manifest().toStdString(), slot.library.toStdString(),
        slot.moduleId.toStdString(), slot.pluginId.toStdString(), package.version.toStdString(), package.sha256.toStdString()};
    if (package.manifestPath.isEmpty()) return module::detail::loadBundledQtModule(manifest);
    manifest.manifestPath = "module.json";
    return module::detail::loadBundledQtModule(manifest, QFileInfo(package.manifestPath).absolutePath());
}

template<class T>
void publishWorkbenchService(Kernel& kernel, const RealmMap& realms, std::vector<ProviderHandle>& providers,
                             const char* key, std::shared_ptr<T> value)
{
    providers.push_back(checked(kernel.services().stage(realms.resolve({key}), std::move(value))));
    checked(providers.back().publish());
}

template<class F>
void withWorkspace(Kernel& kernel, const RealmMap& realms, F&& callback)
{
    auto service = checked(kernel.services().find<WorkspaceExtensionSession>(realms.resolve({workspaceSessionKey})));
    std::exception_ptr failure;
    checked(service.withService([&](WorkspaceExtensionSession& workspace) {
        try { callback(workspace); }
        catch (...) { failure = std::current_exception(); }
    }));
    if (failure) std::rethrow_exception(failure);
}

Result<LoadedWorkspaceRuntime> loadWorkspaceRuntime(Kernel& kernel, const std::shared_ptr<qt::QtScheduler>& scheduler,
                                                    const extensions::Package& package, extensions::ExtensionSource source)
{
    try {
        const auto plugin = package.pluginId.toStdString();
        const auto loaded = checked(extensions::loadQtExtension(package.manifestPath, package.moduleId, package.pluginId,
                                                                package.sha256, source));
        module::QtPlugin contract{plugin, {}, {}};
        if (package.kind == "desktop-layout")
            contract.dependencies.push_back(ServiceRequirement::of<desktop::LayoutServiceV1>({desktop::layoutService}));
        auto runtime = checked(module::qtRuntime(loaded.generation, std::move(contract), scheduler));
        const auto registered = checked(kernel.registerRuntime(plugin, runtime));
        const auto origin = checked(module::ModuleManager().runtimeOrigin(registered.id()));
        if (!origin || origin->generation != loaded.generation)
            return Result<LoadedWorkspaceRuntime>::failure(makeError(ErrorCode::ModuleLoad,
                startupText("extensions.registeredRuntimeDoesNotMatchItsModule").toStdString()));
        return Result<LoadedWorkspaceRuntime>::success({std::move(runtime), {registered.id(), loaded.generation,
            origin->moduleId, package.version.toStdString(), origin->pluginId}});
    } catch (const StartupError& error) { return Result<LoadedWorkspaceRuntime>::failure(error.detail); }
}

/** @brief 首次选择外部模块时创建主实例，插件自行解释配置对象中的字段。 */
std::string initialConfiguration(const std::string& plugin)
{
    const auto empty = checked(loader::parseConfiguration(loader::emptyWorkspaceYaml));
    const auto initial = checked(loader::addConfigurationEntry(
        empty, "main", plugin, "{}", {}, {"extension", "module.json"}));
    return initial.normalizedYaml();
}
/** @brief 按预检阶段选择面向用户的诊断，便于从启动日志定位失败原因。 */
ErrorInfo preflightDiagnostic(ErrorInfo error)
{
    if (error.phase == "module.manifest.read")
        error.phase = "QT_MANIFEST_READ_FAILED";
    else if (error.code == ErrorCode::AbiMismatch)
        error.phase = "QT_MODULE_INCOMPATIBLE";
    else if (error.phase == "module.manifest")
        error.phase = "QT_MANIFEST_INVALID";
    else
        error.phase = "QT_MODULE_PREFLIGHT_FAILED";
    return error;
}

/** @brief 仅系统清单装配使用此分类。保留底层错误用于 stderr，持久日志使用固定说明。 */
ErrorInfo desktopDiagnostic(ErrorInfo error, const ProductPlugin& slot, const extensions::Package& package)
{
    const QFileInfo manifest(package.manifestPath.isEmpty() ? QDir(QCoreApplication::applicationDirPath()).filePath(slot.manifest())
                                                          : package.manifestPath);
    if (!manifest.exists())
        error.phase = "WORKBENCH_DESKTOP_MANIFEST_MISSING";
    else if (error.phase == "module.bundle.identity")
        error.phase = "WORKBENCH_DESKTOP_IDENTITY_INVALID";
    else if (error.phase == "module.hash" && !manifest.dir().exists(slot.library))
        error.phase = "WORKBENCH_DESKTOP_LIBRARY_MISSING";
    else if (error.phase == "module.hash")
        error.phase = "WORKBENCH_DESKTOP_HASH_INVALID";
    else if (error.code == ErrorCode::AbiMismatch || error.phase == "module.image")
        error.phase = "WORKBENCH_DESKTOP_INCOMPATIBLE";
    else
        error.phase = "WORKBENCH_DESKTOP_LOAD_FAILED";
    return error;
}

/** @brief 在创建运行代之前核对清单类型、驻留策略和插件数目。 */
extensions::Package inspectConfiguredModule(const QString& path, const ProductProfile& profile)
{
    const QFileInfo source(path);
    if (source.fileName() != "module.json")
        throw std::runtime_error("Select a module.json manifest for --module.");
    auto root = source.absolutePath().toUtf8().toStdString();
    const auto inspected = module::inspectQtModule(root, "module.json");
    if (!inspected.hasValue())
        throw StartupError(preflightDiagnostic(inspected.error()));
    const auto& manifest = inspected.value().artifact.manifest();
    if (manifest.plugins.size() != 1 || manifest.loader != module::ModuleLoader::QtUi ||
        manifest.unloadPolicy != module::ModuleUnloadPolicy::Resident)
        throw std::runtime_error("This workbench accepts a resident Qt UI module declaring one plugin.");
    const auto moduleId = QString::fromStdString(manifest.moduleId), pluginId = QString::fromStdString(manifest.plugins.front());
    if (profile.reserves(moduleId, pluginId) ||
        extensions::isReservedIdentity(moduleId, pluginId, extensions::ExtensionSource::DevelopmentManifest))
        throw std::runtime_error("The selected business module uses a reserved system identity.");
    extensions::Package package;
    package.moduleId = moduleId;
    package.pluginId = pluginId;
    package.version = QString::fromStdString(manifest.moduleVersion);
    package.sha256 = QString::fromStdString(manifest.sha256);
    package.manifestPath = source.absoluteFilePath();
    package.defaultConfig = "{}";
    package.kind = "business";
    return package;
}
std::optional<PlatformReleaseSource> platformReleaseSource(const QDir& installation)
{
    QFile file(installation.filePath("system/startup/platform-release.json"));
    constexpr int maxBytes = 4096;
    if (!file.open(QIODevice::ReadOnly)) return {};
    const auto bytes = file.read(maxBytes + 1);
    if (bytes.size() > maxBytes || file.error() != QFileDevice::NoError) return {};
    const auto config = QJsonDocument::fromJson(bytes).object();
    const auto source = extensions::detail::readUpdateSource(QJsonObject{
        {"repository", config.value("repository")}, {"repositoryId", config.value("repositoryId")}});
    const auto product = config.value("productId").toString();
    if (config.size() != 4 || config.value("formatVersion") != QJsonValue(2) || !source.hasValue() ||
        product.isEmpty()) return {};
    return PlatformReleaseSource{source.value(), product};
}

/** @brief 保留各资源失败原因，供启动器诊断关闭为何未达静止。 */
ErrorInfo incompleteCleanup(const Result<CleanupReport>& result, const char* message)
{
    if (!result.hasValue()) return result.error();
    auto error = makeError(ErrorCode::CleanupFailed, message);
    error.causes = result.value().errors;
    return error;
}

/** @brief 桌面实现可来自独立 DLL，异常以宿主错误返回。 */
template<class F>
Result<void> callDesktop(F&& call)
{
    try { return call(); }
    catch (const std::exception& error) { return Result<void>::failure(makeError(ErrorCode::CallbackFailed, error.what())); }
    catch (...) { return Result<void>::failure(makeError(ErrorCode::CallbackFailed, "Desktop callback threw.")); }
}

/** @brief 任意线程可报告拒投，只完成当前阶段的 Promise。 */
void observeDelivery(const Task<void>& delivery, Promise<void> settled, const char* phase)
{
    plugin_runtime::detail::TaskAccess::observe(delivery, [settled, phase](Task<void>::Snapshot result) {
        if (result->hasValue()) return;
        auto error = result->error();
        error.phase = phase;
        settled.reject(std::move(error));
    });
}

/** @brief 归档契约的虚调用在启动器内转换为可检查的关闭结果。 */
Result<void> finishArchive(DesktopRunLogOwner& log, bool clean)
{
    try { log.finish(clean); }
    catch (const std::exception& error) { return Result<void>::failure(makeError(ErrorCode::CallbackFailed, error.what())); }
    catch (...) { return Result<void>::failure(makeError(ErrorCode::CallbackFailed, "Workbench log archive close threw.")); }
    return Result<void>::success();
}
} // namespace

Workbench::~Workbench()
{
    if (translator_ && QCoreApplication::instance()) QCoreApplication::removeTranslator(translator_.get());
}

Workbench::Workbench(bool safeDesktop, BundleLaunch launch)
    : scheduler(std::make_shared<qt::QtScheduler>()), kernel(std::make_shared<Kernel>(scheduler)),
      bootstrap_(std::make_shared<DesktopBootstrap>()), selection_(extensions::Catalog::defaultRoot()),
      safeDesktop_(safeDesktop), bundleLaunch_(launch),
      overlays_(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation),
                QCoreApplication::applicationDirPath(), QStringLiteral(PLUGIN_RUNTIME_BUNDLE_CONTRACT))
{
    const QDir userData(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    bootstrap_->preferencesFile = userData.filePath(QStringLiteral("preferences/settings.json")).toUtf8().toStdString();
}

std::shared_ptr<ui::ExtensionControls> Workbench::extensionControls() const
{
    if (!kernel) return {};
    auto service = kernel->services().find<ExtensionControlsHandle>(workbenchServices_.resolve({extensionsService}));
    ExtensionControlsHandle controls;
    if (service.hasValue()) (void)service.value().withService([&](const auto& value) { controls = value; });
    return controls;
}

Result<std::uint64_t> Workbench::writeOutput(std::string text, ui::OutputLevel level,
                                             ui::OutputDiagnostic diagnostic) const
{
    if (!runLog_)
        return Result<std::uint64_t>::failure(makeError(ErrorCode::ContextClosing, "No open run archive."));
    try { return runLog_->write(std::move(text), level, std::move(diagnostic)); }
    catch (const std::exception& error) { return Result<std::uint64_t>::failure(makeError(ErrorCode::CallbackFailed, error.what())); }
    catch (...) { return Result<std::uint64_t>::failure(makeError(ErrorCode::CallbackFailed, "Workbench log write threw.")); }
}

Result<void> Workbench::captureLogOwner()
{
    if (runLog_) return Result<void>::success();
    if (!kernel) return Result<void>::failure(makeError(ErrorCode::ContextClosing, "Workbench closed during startup."));
    auto owner = kernel->services().find<DesktopRunLogOwnerHandle>(workbenchServices_.resolve({desktopLogOwnerKey}));
    if (!owner.hasValue()) return Result<void>::failure(owner.error());
    return owner.value().withService([this](const auto& handle) { runLog_ = handle; });
}

Task<void> Workbench::open(const std::optional<QString>& manifestPath, const QString& workspaceDir)
{
    if (profile_ || closing())
        return failedTask(makeError(ErrorCode::InvalidArgument, "This workbench cannot open another workspace."));
    Promise<void> ready;
    try {
        const auto workbenchRealm = checked(kernel->services().createRealm());
        for (const auto* key : {desktopBootstrapKey, desktopLogBootstrapKey, desktopLogOwnerKey, desktopLogServiceKey,
                                desktopRunLogSinkKey, extensionsService, workspaceInputsKey, workspaceSessionKey,
                                workspaceDataUninstallKey}) {
            workbenchServices_ = checked(workbenchServices_.isolate(key, workbenchRealm));
        }
        publishWorkbenchService(*kernel, workbenchServices_, providers_, desktopLogBootstrapKey,
            std::make_shared<DesktopLogBootstrap>(DesktopLogBootstrap{workspaceDir, PLUGIN_RUNTIME_PRODUCT_VERSION}));
        profile_ = checked(ProductProfile::read(QCoreApplication::applicationDirPath()));
        overlays_.useProductPlugins(profile_->plugins());
        selection_.useDefaultModule(profile_->plugin(ProductRole::Desktop).moduleId);
        auto selection = overlays_.select(bundleLaunch_);
        if (!selection.hasValue()) {
            if (overlays_.selected() != BundleLaunch::Installer) startupFailure_ = StartupFailure::Bundle;
            failedBundleModule_ = overlays_.failedModule();
            throw StartupError(selection.error());
        }
        const auto selected = std::move(selection).value();
        if (!overlays_.messages().isEmpty())
            QCoreApplication::instance()->setProperty(plugin_runtime::detail::bundleMessagesProperty, overlays_.messages());
        const auto& slot = profile_->plugin(ProductRole::Logs);
        const auto candidate = std::find_if(selected.cbegin(), selected.cend(), [&](const auto& package) {
            return package.moduleId == slot.moduleId;
        });
        auto inspected = candidate == selected.cend() ? profile_->logs() : Result<extensions::Package>::success(*candidate);
        auto logPackage = inspected.hasValue() ? std::move(inspected).value() : profile_->placeholder(ProductRole::Logs);
        auto afterLogs = [this, ready, manifestPath, workspaceDir, logPackage, selected](const Result<void>& result) {
            if (closing()) { ready.reject(makeError(ErrorCode::ContextClosing, "Workbench closed during startup.")); return; }
            const auto active = result.hasValue() ? captureLogOwner() : Result<void>::failure(result.error());
            if (!active.hasValue()) {
                if (!logPackage.manifestPath.isEmpty()) {
                    startupFailure_ = StartupFailure::Bundle;
                    failedBundleModule_ = logPackage.moduleId;
                    ready.reject(active.error());
                    return;
                }
                std::cerr << "[WORKBENCH_LOGS_UNAVAILABLE]: " << active.error().message << '\n';
            }
            openServices(manifestPath, workspaceDir, logPackage, selected, ready);
        };
        if (!inspected.hasValue()) afterLogs(Result<void>::failure(inspected.error()));
        else {
            try {
                auto mounted = mountProductService(logPackage, slot, desktopLogsContract(), logRuntime_);
                observeDelivery(mounted.ready().thenOn(scheduler, afterLogs), ready, "WORKBENCH_STARTUP_DELIVERY_FAILED");
            } catch (const StartupError& error) { afterLogs(Result<void>::failure(error.detail)); }
        }
    } catch (const StartupError& error) { ready.reject(error.detail); }
      catch (const std::exception& error) { ready.reject(makeError(ErrorCode::ModuleLoad, error.what())); }
    return ready.task();
}

void Workbench::openServices(const std::optional<QString>& manifestPath, const QString& workspaceDir,
                             extensions::Package logs, const QVector<extensions::Package>& selected, Promise<void> ready)
{
    try {
        const auto productPackage = [&](ProductRole role) {
            const auto& slot = profile_->plugin(role);
            const auto candidate = std::find_if(selected.cbegin(), selected.cend(), [&](const auto& package) {
                return package.moduleId == slot.moduleId;
            });
            return candidate == selected.cend() ? profile_->package(role) : Result<extensions::Package>::success(*candidate);
        };
        auto extensions = checked(productPackage(ProductRole::Extensions));
        auto desktopPackage = productPackage(ProductRole::Desktop);
        if (!desktopPackage.hasValue()) defaultDesktopError_ = desktopPackage.error();
        bundled_ = {std::move(logs), std::move(extensions), desktopPackage.hasValue() ? std::move(desktopPackage).value()
                                                                                   : profile_->placeholder(ProductRole::Desktop)};
        QJsonObject moduleMessages{{startupModuleId, plugin_runtime::detail::messageDefaults(plugin_runtime::detail::MessageCatalog::Startup)}};
        const auto application = QDir(QCoreApplication::applicationDirPath());
        for (int index = 0; index < bundled_.size(); ++index) {
            const auto& package = bundled_.at(index);
            const auto& slot = profile_->plugins().at(static_cast<std::size_t>(index));
            const auto deployed = package.manifestPath.isEmpty()
                ? plugin_runtime::detail::readMessageFile(application.filePath(QStringLiteral("system/%1/messages.en.json").arg(slot.role)))
                : QJsonObject{};
            const auto& defaults = deployed.isEmpty() ? package.defaultMessages : deployed;
            if (!defaults.isEmpty()) moduleMessages.insert(package.moduleId, defaults);
        }
        QCoreApplication::instance()->setProperty(plugin_runtime::detail::messageSourcesProperty, moduleMessages);
        observeDelivery(mountWorkspaceExtensions().thenOn(scheduler, [this, ready, manifestPath, workspaceDir](const Result<void>& mounted) {
            if (!mounted.hasValue()) {
                const auto& package = bundled_.at(static_cast<int>(ProductRole::Extensions));
                if (!package.manifestPath.isEmpty()) {
                    startupFailure_ = StartupFailure::Bundle;
                    failedBundleModule_ = package.moduleId;
                }
                ready.reject(mounted.error());
            } else if (closing()) ready.reject(makeError(ErrorCode::ContextClosing, "Workbench closed during startup."));
            else openDesktop(manifestPath, workspaceDir, ready);
        }), ready, "WORKBENCH_STARTUP_DELIVERY_FAILED");
    } catch (const StartupError& error) { ready.reject(error.detail); }
      catch (const std::exception& error) { ready.reject(makeError(ErrorCode::ModuleLoad, error.what())); }
}

Instance Workbench::mountProductService(const extensions::Package& package, const ProductPlugin& slot,
                                        module::QtPlugin contract, RuntimeId& runtimeId)
{
    const auto loaded = loadProductModule(slot, package);
    if (!loaded.hasValue()) {
        auto error = loaded.error();
        error.phase = "WORKBENCH_PRODUCT_SERVICE_LOAD_FAILED";
        throw StartupError(std::move(error));
    }
    contract.id = slot.pluginId.toStdString();
    auto negotiated = checked(module::qtRuntime(loaded.value().generation, std::move(contract), scheduler));
    auto runtime = checked(kernel->registerRuntime(slot.pluginId.toStdString(), negotiated));
    runtimeId = runtime.id();
    return checked(kernel->mount(runtime, {}, workbenchServices_));
}

Task<void> Workbench::mountWorkspaceExtensions()
{
    const auto defaults = profile_->defaultExtensions();
    if (!defaults.hasValue()) (void)writeOutput(defaults.error().message, ui::OutputLevel::Warning,
                                               {{}, "WORKBENCH_DEFAULT_EXTENSIONS_UNAVAILABLE"});
    WorkspaceInputs inputs{kernel, scheduler, [this] { return closing(); },
        [this] { return desktopConfirmed_ ? selection_.selected() : QString{}; }, [this] { return selection_.requested(); },
        [this](QString id) { return selection_.request(std::move(id)); },
        [this] {
            if (!restartRequested) return Result<void>::failure(makeError(ErrorCode::ConfigConflict, "Restart unavailable."));
            QTimer::singleShot(0, restartRequested);
            return Result<void>::success();
        }, [this](const extensions::Package& package, extensions::ExtensionSource source) {
            if (profile_->reserves(package.moduleId, package.pluginId))
                return Result<LoadedWorkspaceRuntime>::failure(makeError(ErrorCode::ConfigInvalid, "The extension uses a reserved system identity."));
            return loadWorkspaceRuntime(*kernel, scheduler, package, source);
        }, bundled_, QStringLiteral(PLUGIN_RUNTIME_PRODUCT_VERSION),
        installPlatformUpdate && managedPlatformUpdateAvailable()
            ? platformReleaseSource(QDir(QCoreApplication::applicationDirPath())) : std::nullopt,
        installPlatformUpdate, platformUpdateResult, [this](const BundledUpdateSetup& setup) {
            if (closing()) return Result<void>::failure(makeError(ErrorCode::ContextClosing, "The workbench is closing."));
            const auto current = std::find_if(bundled_.cbegin(), bundled_.cend(), [&](const auto& item) {
                return item.moduleId == setup.moduleId;
            });
            if (current == bundled_.cend())
                return Result<void>::failure(makeError(ErrorCode::InvalidArgument, "Unknown bundled plugin."));
            return overlays_.stage(setup, *current);
        }, QStringLiteral(PLUGIN_RUNTIME_BUNDLE_CONTRACT), defaults.hasValue() ? defaults.value() : QVector<DefaultExtension>{},
        QLatin1String(distribution::githubOAuthClientId)};
    publishWorkbenchService(*kernel, workbenchServices_, providers_, workspaceInputsKey,
                           std::make_shared<WorkspaceInputs>(std::move(inputs)));
    auto dataUninstall = std::make_shared<WorkspacePluginDataUninstall>();
    dataUninstall->canDeleteLocalData = [this](const extensions::Package& package) -> Result<bool> {
        if (closing() || package.packageHash.isEmpty() || profile_->reserves(package.moduleId, package.pluginId) ||
            extensions::isReservedIdentity(package.moduleId, package.pluginId))
            return Result<bool>::success(false);
        const auto path = QFileInfo(package.manifestPath).canonicalFilePath();
        if (path.isEmpty()) return Result<bool>::success(false);
        const auto snapshots = module::ModuleManager().snapshot();
        if (!snapshots.hasValue()) return Result<bool>::failure(snapshots.error());
        for (const auto& item : snapshots.value()) {
            if (item.role != module::GenerationRole::Current || !item.descriptorAccepted ||
                item.manifest.moduleId != package.moduleId.toStdString() ||
                item.manifest.sha256 != package.sha256.toStdString() ||
                path.compare(QString::fromStdString(item.manifestPath), Qt::CaseInsensitive) != 0)
                continue;
            return module::supportsQtPluginDataUninstall(item.generation, package.pluginId);
        }
        return extensions::advertisesQtExtensionDataUninstall(package.manifestPath, package.moduleId, package.pluginId,
                                                              package.sha256);
    };
    dataUninstall->deleteLocalData = [this](const extensions::Package& package, const QStringList& configurations) {
        if (closing() || package.packageHash.isEmpty() || profile_->reserves(package.moduleId, package.pluginId))
            return Result<void>::failure(makeError(ErrorCode::InvalidArgument, "Data uninstall requires an installed workspace package."));
        const auto loaded = extensions::loadQtExtension(package.manifestPath, package.moduleId, package.pluginId, package.sha256);
        if (!loaded.hasValue()) return Result<void>::failure(loaded.error());
        return module::deleteQtPluginLocalData(loaded.value().generation, package.pluginId, configurations);
    };
    publishWorkbenchService(*kernel, workbenchServices_, providers_, workspaceDataUninstallKey, std::move(dataUninstall));
    const auto& package = bundled_.at(static_cast<int>(ProductRole::Extensions));
    try { return mountProductService(package, profile_->plugin(ProductRole::Extensions), workspaceExtensionsContract(),
                                     extensionsRuntime_).ready(); }
    catch (const StartupError& error) { return failedTask(error.detail); }
}

void Workbench::openDesktop(const std::optional<QString>& manifestPath, const QString& workspaceDir, Promise<void> ready)
{
    try {
        const auto& slot = profile_->plugin(ProductRole::Desktop);
        const auto selected = checked(selection_.begin(safeDesktop_ || overlays_.isTrying(slot.moduleId)));
        auto package = bundled_.at(static_cast<int>(ProductRole::Desktop));
        if (selected == slot.moduleId) {
            if (defaultDesktopError_) throw StartupError(*defaultDesktopError_);
        } else {
            withWorkspace(*kernel, workbenchServices_, [&](WorkspaceExtensionSession& workspace) {
                const auto installed = checked(workspace.installed());
                const auto found = std::find_if(installed.cbegin(), installed.cend(), [&](const auto& item) {
                    return item.moduleId == selected && item.kind == "desktop";
                });
                if (found == installed.cend())
                    throw StartupError(makeError(ErrorCode::DependencyMissing, "Selected desktop is missing."));
                if (profile_->reserves(found->moduleId, found->pluginId) ||
                    found->workbenchContract != QStringLiteral(PLUGIN_RUNTIME_BUNDLE_CONTRACT))
                    throw StartupError(makeError(ErrorCode::AbiMismatch, "Selected desktop does not implement the workbench contract."));
                package = *found;
            });
        }
        activeDesktop_ = package;
        if (selected != slot.moduleId && !package.defaultMessages.isEmpty()) {
            auto sources = QCoreApplication::instance()->property(plugin_runtime::detail::messageSourcesProperty).value<QJsonObject>();
            sources.insert(package.moduleId, package.defaultMessages);
            QCoreApplication::instance()->setProperty(plugin_runtime::detail::messageSourcesProperty, sources);
        }
        extensions::Language activeLanguage;
        withWorkspace(*kernel, workbenchServices_, [&](WorkspaceExtensionSession& workspace) {
            if (!safeDesktop_) {
                auto language = workspace.selectedLanguage();
                if (language.hasValue()) activeLanguage = std::move(language).value();
            }
            workspace.setActiveLanguage(activeLanguage);
        });
        bootstrap_->translations = activeLanguage.messages;
        const QDir workspace(QDir(workspaceDir).absolutePath());
        bootstrap_->workspaceLabel = workspace.dirName();
        if (bootstrap_->workspaceLabel.isEmpty())
            bootstrap_->workspaceLabel = QDir::toNativeSeparators(workspace.absolutePath());
        QLocale::setDefault(QLocale(activeLanguage.locale));
        translator_ = std::make_unique<plugin_runtime::detail::DesktopMessageTranslator>(activeLanguage.messages);
        QCoreApplication::installTranslator(translator_.get());
        publishWorkbenchService(*kernel, workbenchServices_, providers_, schedulerService,
                                std::make_shared<std::shared_ptr<qt::QtScheduler>>(scheduler));
        publishWorkbenchService(*kernel, workbenchServices_, providers_, desktopBootstrapKey, bootstrap_);
        const auto external = selection_.attemptedExternal();
        const auto loaded = external
            ? extensions::loadQtExtension(package.manifestPath, package.moduleId, package.pluginId, package.sha256)
            : loadProductModule(slot, package);
        if (!loaded.hasValue())
            throw StartupError(external ? loaded.error() : desktopDiagnostic(loaded.error(), slot, package));
        auto contract = desktopContract();
        contract.id = package.pluginId.toStdString();
        auto negotiated = module::qtRuntime(loaded.value().generation, std::move(contract), scheduler);
        if (!negotiated.hasValue())
            throw StartupError(external ? negotiated.error() : desktopDiagnostic(negotiated.error(), slot, package));
        auto runtime = checked(kernel->registerRuntime(package.pluginId.toStdString(), negotiated.value()));
        desktopRuntime_ = runtime.id();
        desktopInstance_ = checked(kernel->mount(runtime, {}, workbenchServices_));
        observeDelivery(desktopInstance_->ready().thenOn(scheduler, [this, ready, manifestPath, workspaceDir,
                moduleId = package.moduleId, pluginId = package.pluginId,
                generation = loaded.value().generation](const Result<void>& active) {
            if (!active.hasValue()) {
                auto error = active.error();
                error.phase = "WORKBENCH_DESKTOP_ACTIVATION_FAILED";
                ready.reject(desktopStartupError(std::move(error)));
                return;
            }
            if (closing()) { ready.reject(makeError(ErrorCode::ContextClosing, "Workbench closed during startup.")); return; }
            if (!desktop()) {
                ready.reject(desktopStartupError(makeError(ErrorCode::ActivationFailed, "Desktop did not provide a workbench window.")));
                return;
            }
            try {
                const auto message = plugin_runtime::startupText("startup.moduleGeneration").arg(pluginId, moduleId).arg(generation.value());
                (void)writeOutput(message.toStdString(), ui::OutputLevel::Info, {{}, "WORKBENCH_DESKTOP_ACTIVE"});
                openWorkspace(manifestPath, workspaceDir);
                ready.resolve();
            } catch (const StartupError& error) { ready.reject(error.detail); }
              catch (const std::exception& error) { ready.reject(makeError(ErrorCode::ConfigInvalid, error.what())); }
        }), ready, "WORKBENCH_STARTUP_DELIVERY_FAILED");
    } catch (const StartupError& error) { ready.reject(desktopStartupError(error.detail)); }
      catch (const std::exception& error) { ready.reject(desktopStartupError(makeError(ErrorCode::ModuleLoad, error.what()))); }
}

ErrorInfo Workbench::desktopStartupError(ErrorInfo error)
{
    if (selection_.attemptedExternal()) {
        startupFailure_ = StartupFailure::SelectedDesktop;
        error.phase = "WORKBENCH_SELECTED_DESKTOP_FAILED";
    } else if (activeDesktop_ && !activeDesktop_->manifestPath.isEmpty()) {
        startupFailure_ = StartupFailure::Bundle;
        failedBundleModule_ = activeDesktop_->moduleId;
    }
    return error;
}

Result<void> Workbench::showDesktop(std::function<void()> closeRequested)
{
    if (workspaceOpeningError_) return Result<void>::failure(*workspaceOpeningError_);
    const auto view = desktop();
    auto shown = callDesktop([&] {
        if (!view) return Result<void>::failure(makeError(ErrorCode::ActivationFailed, "Desktop window unavailable."));
        auto bound = view->onCloseRequested(std::move(closeRequested));
        return bound.hasValue() ? view->show() : bound;
    });
    return shown.hasValue() ? shown : Result<void>::failure(desktopStartupError(std::move(shown).error()));
}

Result<void> Workbench::confirmDesktopStartup()
{
    if (workspaceOpeningError_) return Result<void>::failure(*workspaceOpeningError_);
    const auto view = desktop();
    const auto visible = callDesktop([&] {
        return activeDesktop_ && view && view->isVisible() ? Result<void>::success()
            : Result<void>::failure(makeError(ErrorCode::ActivationFailed,
                startupText("startup.selectedDesktopDidNotPresentAVisible").toStdString()));
    });
    if (!visible.hasValue()) return Result<void>::failure(desktopStartupError(visible.error()));
    try {
        checked(selection_.confirm());
        desktopConfirmed_ = true;
        withWorkspace(*kernel, workbenchServices_, [this](WorkspaceExtensionSession& workspace) {
            workspace.setActiveDesktop(*activeDesktop_);
        });
        return Result<void>::success();
    } catch (const StartupError& error) { return Result<void>::failure(desktopStartupError(error.detail)); }
}

/** @brief 只有被实际显示的选定桌面才能确认预装试用。 */
Result<void> Workbench::confirmBundledStartup()
{
    if (!desktopConfirmed_)
        return Result<void>::failure(makeError(ErrorCode::ActivationFailed, "Desktop startup has not been confirmed."));
    return overlays_.confirm();
}

/** @brief 读取和验证原工作区；失败进入恢复，桌面绑定错误继续走启动失败。 */
void Workbench::openWorkspace(const std::optional<QString>& manifestPath, const QString& workspaceDir)
{
    using namespace loader;
    const auto view = desktop();
    if (closing() || !view)
        throw StartupError(makeError(ErrorCode::ContextClosing, "Workbench closed during startup."));
    std::vector<RuntimeId> protectedRuntimes;
    try {
        const auto selected = manifestPath ? std::optional{inspectConfiguredModule(*manifestPath, *profile_)} : std::nullopt;
        const QDir directory(workspaceDir);
        if (!directory.mkpath("."))
            throw StartupError(makeError(ErrorCode::ConfigIo, "Cannot create the selected workspace directory."));
        auto source = checked(readWorkspaceSource(directory,
            selected ? initialConfiguration(selected->pluginId.toStdString()) : emptyWorkspaceYaml));
        checked(checkWorkspaceIdentities(source.target, &*profile_));
        withWorkspace(*kernel, workbenchServices_, [&](WorkspaceExtensionSession& workspace) {
            protectedRuntimes = workspace.prepare(source.target, selected);
            auto driver = workspace.driver();
            checked(driver->configurationDefinitions()->validate(source.target));
            auto writer = std::make_shared<QtConfigurationWriter>(directory.absoluteFilePath("session.yaml"));
            session = std::make_shared<ConfigurationSession>(scheduler, driver, std::move(writer), std::move(source.disk),
                                                             workspaceYamlLimits());
        });
        initial_ = std::move(source.text);
    } catch (const StartupError& error) {
        workspaceOpeningError_ = error.detail;
        return;
    } catch (const std::exception& error) {
        workspaceOpeningError_ = makeError(ErrorCode::ConfigInvalid, error.what());
        return;
    }
    withWorkspace(*kernel, workbenchServices_, [&](WorkspaceExtensionSession& workspace) { workspace.bindSession(session); });
    protectedRuntimes.push_back(desktopRuntime_);
    if (logRuntime_.valid()) protectedRuntimes.push_back(logRuntime_);
    protectedRuntimes.push_back(extensionsRuntime_);
    auto bound = callDesktop([&] { return view->bindWorkspace(kernel, session, initial_, std::move(protectedRuntimes)); });
    if (!bound.hasValue()) throw StartupError(desktopStartupError(bound.error()));
}

loader::AcceptedTarget Workbench::applyInitial()
{
    if (workspaceOpeningError_) throw StartupError(*workspaceOpeningError_);
    return checked(session->apply(checked(session->preview(initial_))));
}

Task<void> Workbench::close()
{
    if (!scheduler->isCurrentThread())
        return failedTask(makeError(ErrorCode::WrongThread, "Workbench close requires the application thread."));
    if (closing())
        return closed_.task();
    closePhase_ = ClosePhase::Preparing;
    closed_ = Promise<void>{};
    const auto settled = closed_.task();
    if (!session) {
        finishClosePreparation();
        return settled;
    }
    auto prepared = loader::detail::SessionClosePreparation::begin(*session);
    if (!prepared.hasValue()) {
        cancelClosePreparation(prepared.error());
        return settled;
    }
    closePreparation_ = std::make_unique<loader::detail::SessionClosePreparation>(std::move(prepared).value());
    observeDelivery(closePreparation_->saved().thenOn(scheduler, [this](const Result<void>& saved) {
        if (!saved.hasValue()) cancelClosePreparation(saved.error());
        else finishClosePreparation();
    }), closed_, "WORKBENCH_CLOSE_PREPARATION_DELIVERY_FAILED");
    return settled;
}

/** @brief 先释放配置门禁，再报告可重试错误。 */
void Workbench::cancelClosePreparation(ErrorInfo error)
{
    closePreparation_.reset();
    if (error.code == ErrorCode::SchedulerClosed || error.code == ErrorCode::ContextClosing) {
        failCleanup(std::move(error), "WORKBENCH_CLOSE_PREPARATION_FAILED");
        return;
    }
    closePhase_ = ClosePhase::Open;
    closed_.reject(std::move(error));
}

/** @brief 在排空前持久化启动选择。恢复窗口没有 Session，仍须取得相同的延期回执。 */
void Workbench::finishClosePreparation()
{
    if (!failedBundle()) {
        const auto deferred = overlays_.defer();
        if (!deferred.hasValue()) { cancelClosePreparation(deferred.error()); return; }
    }
    if (selection_.attemptedExternal()) {
        const auto deferred = selection_.defer();
        if (!deferred.hasValue()) { cancelClosePreparation(deferred.error()); return; }
    }
    if (!closePreparation_) {
        closePhase_ = ClosePhase::Draining;
        closeConsumers();
        return;
    }
    auto drained = closePreparation_->commit();
    if (!drained.hasValue()) { cancelClosePreparation(drained.error()); return; }
    closePreparation_.reset();
    closePhase_ = ClosePhase::Draining;
    observeDelivery(drained.value().thenOn(scheduler, [this](const Result<void>& result) {
        if (result.hasValue()) closeConsumers();
        else failCleanup(result.error(), "WORKBENCH_SESSION_CLEANUP_FAILED");
    }), closed_, "WORKBENCH_SESSION_CLEANUP_DELIVERY_FAILED");
}

void Workbench::failCleanup(ErrorInfo error, const char* phase)
{
    if (runLog_) {
        ui::OutputDiagnostic diagnostic{{}, phase};
        if (error.operation.valid()) diagnostic.operation = error.operation;
        const auto message = plugin_runtime::startupText("startup.incompleteCleanup").arg(QString::fromLatin1(phase));
        auto written = writeOutput(message.toStdString(), ui::OutputLevel::Error, std::move(diagnostic));
        if (!written.hasValue()) error.causes.push_back(written.error());
        auto archived = finishArchive(*runLog_, false);
        if (!archived.hasValue()) error.causes.push_back(archived.error());
    }
    if (!error.phase.empty() && error.phase != phase) {
        auto wrapped = makeError(error.code, error.message);
        wrapped.operation = error.operation;
        wrapped.causes.push_back(std::move(error));
        error = std::move(wrapped);
    }
    error.phase = phase;
    closed_.reject(std::move(error));
}

void Workbench::closeConsumers()
{
    // Session.close drains managed entries before the desktop closes its widget tree.
    auto snapshot = kernel->snapshot();
    if (!snapshot.hasValue()) { failCleanup(snapshot.error(), "WORKBENCH_CONSUMER_CLEANUP_FAILED"); return; }
    std::vector<Instance> consumers;
    for (const auto& row : snapshot.value().instances) {
        if (row.runtime == logRuntime_ || row.runtime == extensionsRuntime_ || row.runtime == desktopRuntime_) continue;
        auto found = kernel->findInstance(row.instance);
        if (!found.hasValue()) { failCleanup(found.error(), "WORKBENCH_CONSUMER_CLEANUP_FAILED"); return; }
        consumers.push_back(std::move(found).value());
    }
    if (consumers.empty()) { closeDesktop(); return; }
    struct Drain { std::size_t remaining; std::vector<ErrorInfo> errors; };
    auto drain = std::make_shared<Drain>(Drain{consumers.size(), {}});
    for (const auto& consumer : consumers) {
        observeDelivery(consumer.stop().thenOn(scheduler, [this, drain](const Result<CleanupReport>& result) {
            if (!result.hasValue() || !result.value().quiescent)
                drain->errors.push_back(incompleteCleanup(result, "Desktop consumer did not finish cleanup."));
            if (--drain->remaining == 0) {
                if (drain->errors.empty()) { closeDesktop(); return; }
                auto error = makeError(ErrorCode::CleanupFailed, "Workbench consumers did not finish cleanup.");
                error.causes = std::move(drain->errors);
                failCleanup(std::move(error), "WORKBENCH_CONSUMER_CLEANUP_FAILED");
            }
        }), closed_, "WORKBENCH_CONSUMER_CLEANUP_DELIVERY_FAILED");
    }
}

void Workbench::closeDesktop()
{
    if (!desktopInstance_) { closeKernel(); return; }
    observeDelivery(desktopInstance_->stop().thenOn(scheduler, [this](const Result<CleanupReport>& result) {
        if (!result.hasValue() || !result.value().quiescent) {
            failCleanup(incompleteCleanup(result, "Desktop did not close."), "WORKBENCH_DESKTOP_CLEANUP_FAILED");
            return;
        }
        desktopInstance_.reset();
        closeKernel();
    }), closed_, "WORKBENCH_DESKTOP_CLEANUP_DELIVERY_FAILED");
}

void Workbench::closeKernel()
{
    if (logRuntime_.valid()) (void)captureLogOwner();
    observeDelivery(kernel->close().thenOn(scheduler, [this](const Result<CleanupReport>& result) {
        if (!result.hasValue() || !result.value().quiescent) {
            failCleanup(incompleteCleanup(result, "Kernel did not finish cleanup."), "WORKBENCH_KERNEL_CLEANUP_FAILED");
            return;
        }
        for (auto& provider : providers_) {
            auto retired = provider.retire();
            if (!retired.hasValue()) { failCleanup(retired.error(), "WORKBENCH_PROVIDER_CLEANUP_FAILED"); return; }
            auto released = provider.release();
            if (!released.hasValue()) { failCleanup(released.error(), "WORKBENCH_PROVIDER_CLEANUP_FAILED"); return; }
        }
        providers_.clear();
        session.reset();
        kernel.reset();
        if (runLog_) {
            const auto message = QStringLiteral("WORKBENCH_CLEANUP_COMPLETE: ") +
                plugin_runtime::startupText("startup.pluginAndKernelResourcesReleased");
            auto marker = writeOutput(message.toStdString(), ui::OutputLevel::Info, {{}, "WORKBENCH_CLEANUP_COMPLETE"});
            auto archived = finishArchive(*runLog_, marker.hasValue());
            if (!marker.hasValue() || !archived.hasValue()) {
                auto error = makeError(ErrorCode::CleanupFailed, "Workbench run archive did not finish cleanly.");
                error.phase = "WORKBENCH_ARCHIVE_CLEANUP_FAILED";
                if (!marker.hasValue()) error.causes.push_back(marker.error());
                if (!archived.hasValue()) error.causes.push_back(archived.error());
                closed_.reject(std::move(error));
                return;
            }
            runLog_.reset();
        }
        closePhase_ = ClosePhase::Closed;
        closed_.resolve();
    }), closed_, "WORKBENCH_KERNEL_CLEANUP_DELIVERY_FAILED");
}
} // namespace plugin_runtime::workbench
