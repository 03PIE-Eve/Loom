/** @file workbench.cpp
 * @brief 装配工作区的模块、配置会话与 UI 服务，协调保存和关闭。
 */
#include "workbench.hpp"
#include "distribution_identity.hpp"
#include "platform_update.hpp"
#include "workspace_extension_contract.hpp"
#include "package_compatibility.hpp"
#include <plugin_runtime/host/workspace.hpp>
#include "startup_result.hpp"
#include "qt_artifact_load_p.hpp"
#include "desktop_text.hpp"
#include "desktop_extensions.hpp"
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

/** @brief 本地化由宿主持有，业务实例不因扩展管理器换代而失效。 */
class WorkspaceLocalization final : public ui::LocalizationService {
public:
    /** @brief 只保存工作区弱引用，避免服务目录反向持有内核。 */
    WorkspaceLocalization(std::weak_ptr<HostWorkspace> workspace, const extensions::Package& desktop,
                          const extensions::Language& language, const extensions::ICatalog& catalog)
        : workspace_(std::move(workspace)), desktopId_(desktop.moduleId),
          desktop_(packageLocalization(desktop, language, catalog)) {}
    /** @brief 优先使用装配时捕获的桌面资源。 */
    ui::Localization forModule(const QString& moduleId) const override
    {
        if (moduleId == desktopId_) return desktop_;
        const auto workspace = workspace_.lock();
        return workspace ? workspace->localization(moduleId) : ui::Localization{desktop_.locale, {}};
    }
private:
    std::weak_ptr<HostWorkspace> workspace_;
    QString desktopId_;
    ui::Localization desktop_;
};

/** @brief 仅在管理器处于活动状态时同步投递，异常保留原始诊断。 */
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

/** @brief 核对工作台契约后登记实际 Qt 运行代，开发清单走独立的预检规则。 */
Result<LoadedWorkspaceRuntime> loadWorkspaceRuntime(Kernel& kernel, const std::shared_ptr<qt::QtScheduler>& scheduler,
                                                    const extensions::Package& package, extensions::ExtensionSource source)
{
    try {
        if (source == extensions::ExtensionSource::InstalledPackage &&
            !supportsWorkbenchContract(package, QStringLiteral(PLUGIN_RUNTIME_BUNDLE_CONTRACT)))
            return Result<LoadedWorkspaceRuntime>::failure(makeError(ErrorCode::AbiMismatch, "Workspace package contract mismatch."));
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
    desktopExtensions_ = std::make_shared<DesktopExtensions>();
    desktopExtensions_->attach(*bootstrap_);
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

void Workbench::updateExtensions(ExtensionControlsHandle controls)
{
    std::optional<ServiceRef<WorkspaceExtensionSession>> service;
    if (controls && kernel) {
        const auto entry = kernel->services().find<WorkspaceExtensionSession>(workbenchServices_.resolve({workspaceSessionKey}));
        if (entry.hasValue()) service = entry.value();
    }
    desktopExtensions_->bind(std::move(controls), std::move(service));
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
    const auto archive = kernel->services().find<ui::detail::DesktopArchiveHandle>(
        workbenchServices_.resolve({desktopLogServiceKey}));
    if (!archive.hasValue()) return Result<void>::failure(archive.error());
    const auto read = archive.value().withService([this](const auto& handle) { bootstrap_->archive = handle; });
    if (!read.hasValue()) return read;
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
                logInstance_ = mountProductService(logPackage, slot, desktopLogsContract(), logRuntime_);
                observeDelivery(logInstance_->ready().thenOn(scheduler, afterLogs), ready, "WORKBENCH_STARTUP_DELIVERY_FAILED");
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
        // 清理门锁覆盖恢复、工作区装配和整个会话，扩展管理器可独立退役。
        auto protection = std::make_unique<WorkspacePurgeRegistry>(QDir(extensions::Catalog::defaultRoot()).filePath("uninstall"));
        checked(protection->enter());
        catalog_ = std::make_shared<extensions::Catalog>();
        const auto recovered = catalog_->recover(QDir(workspaceDir).absoluteFilePath("session.yaml"));
        if (!recovered.hasValue()) {
            workspaceOpeningError_ = recovered.error();
            ready.resolve();
            return;
        }
        const auto collected = catalog_->collectRetired();
        if (!collected.hasValue())
            (void)writeOutput(collected.error().message, ui::OutputLevel::Warning, {{}, "WORKBENCH_ARTIFACT_CLEANUP_PENDING"});
        auto extensionPackage = productPackage(ProductRole::Extensions);
        auto desktopPackage = productPackage(ProductRole::Desktop);
        if (!desktopPackage.hasValue()) defaultDesktopError_ = desktopPackage.error();
        bundled_ = {std::move(logs), extensionPackage.hasValue() ? std::move(extensionPackage).value()
            : profile_->placeholder(ProductRole::Extensions), desktopPackage.hasValue() ? std::move(desktopPackage).value()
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
        // 首次安装与恢复只执行一次。重挂管理器不能改写目录或再次应用工作区目标。
        const auto defaults = profile_->defaultExtensions();
        if (!defaults.hasValue()) {
            (void)writeOutput(defaults.error().message, ui::OutputLevel::Warning, {{}, "WORKBENCH_DEFAULT_EXTENSIONS_UNAVAILABLE"});
        } else {
            for (const auto& entry : defaults.value()) {
                const auto package = extensions::Catalog::preview(entry.archivePath);
                if (package.hasValue() && package.value().packageHash == entry.sha256 &&
                    !profile_->reserves(package.value().moduleId, package.value().pluginId) &&
                    supportsWorkbenchContract(package.value(), QStringLiteral(PLUGIN_RUNTIME_BUNDLE_CONTRACT)) &&
                    catalog_->installDefault(entry.archivePath, entry.sha256).hasValue()) continue;
                (void)writeOutput(workspaceText("extensions.defaultInstallFailed").arg(QFileInfo(entry.archivePath).fileName()).toStdString(),
                                  ui::OutputLevel::Warning, {{}, "EXTENSION_DEFAULT_INSTALL_FAILED"});
            }
        }
        if (!safeDesktop_) {
            auto language = catalog_->selectedLanguage();
            if (language.hasValue()) activeLanguage_ = std::move(language).value();
        }
        workspace_ = std::make_shared<HostWorkspace>(scheduler, kernel, catalog_, std::move(protection),
            [this](const extensions::Package& candidate, extensions::ExtensionSource source) {
                if (profile_->reserves(candidate.moduleId, candidate.pluginId))
                    return Result<LoadedWorkspaceRuntime>::failure(makeError(ErrorCode::ConfigInvalid, "The extension uses a reserved system identity."));
                return loadWorkspaceRuntime(*kernel, scheduler, candidate, source);
            }, [this](std::string text, ui::OutputLevel level, ui::OutputDiagnostic diagnostic) {
                (void)writeOutput(std::move(text), level, std::move(diagnostic));
            }, bundled_, activeLanguage_);
        openWorkspace(manifestPath, workspaceDir);
        auto mounting = extensionPackage.hasValue() ? mountWorkspaceExtensions() : failedTask(extensionPackage.error());
        observeDelivery(mounting.thenOn(scheduler, [this, ready, workspaceDir](const Result<void>& mounted) {
            if (!mounted.hasValue()) {
                const auto& package = bundled_.at(static_cast<int>(ProductRole::Extensions));
                if (!package.manifestPath.isEmpty()) {
                    startupFailure_ = StartupFailure::Bundle;
                    failedBundleModule_ = package.moduleId;
                }
                if (startupFailure_ == StartupFailure::Bundle) { ready.reject(mounted.error()); return; }
                (void)writeOutput(mounted.error().message, ui::OutputLevel::Warning, {{}, "WORKBENCH_EXTENSIONS_UNAVAILABLE"});
            }
            if (closing()) { ready.reject(makeError(ErrorCode::ContextClosing, "Workbench closed during startup.")); return; }
            updateExtensions(extensionControls());
            openDesktop(workspaceDir, ready);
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

/** @brief 发布由宿主保管的目录和更新端口后激活管理器。 */
Task<void> Workbench::mountWorkspaceExtensions()
{
    WorkspaceInputs inputs{catalog_, scheduler, [this] { return closing(); },
        [this] { return desktopConfirmed_ ? selection_.selected() : QString{}; }, [this] { return selection_.requested(); },
        [this](QString id) { return selection_.request(std::move(id)); },
        [this] {
            if (!restartRequested) return Result<void>::failure(makeError(ErrorCode::ConfigConflict, "Restart unavailable."));
            QTimer::singleShot(0, restartRequested);
            return Result<void>::success();
        }, [this](std::string text, ui::OutputLevel level, ui::OutputDiagnostic diagnostic) {
            return writeOutput(std::move(text), level, std::move(diagnostic));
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
        }, QStringLiteral(PLUGIN_RUNTIME_BUNDLE_CONTRACT),
        QLatin1String(distribution::githubOAuthClientId),
        [this](const extensions::ReviewedPackage& review, const QString& fingerprint) {
            return replaceInstalled(review, fingerprint);
        },
        [this](const QString& id, const QString& hash) { return previewInstalled(id, hash); }};
    publishWorkbenchService(*kernel, workbenchServices_, providers_, workspaceInputsKey,
                           std::make_shared<WorkspaceInputs>(std::move(inputs)));
    auto dataUninstall = std::make_shared<WorkspacePluginDataUninstall>();
    dataUninstall->canDeleteLocalData = [this](const extensions::Package& package) -> Result<bool> {
        if (closing() || !supportsWorkbenchContract(package, QStringLiteral(PLUGIN_RUNTIME_BUNDLE_CONTRACT)) ||
            package.packageHash.isEmpty() || profile_->reserves(package.moduleId, package.pluginId) ||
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
        if (closing() || !supportsWorkbenchContract(package, QStringLiteral(PLUGIN_RUNTIME_BUNDLE_CONTRACT)) ||
            package.packageHash.isEmpty() || profile_->reserves(package.moduleId, package.pluginId))
            return Result<void>::failure(makeError(ErrorCode::InvalidArgument, "Data uninstall requires an installed workspace package."));
        const auto loaded = extensions::loadQtExtension(package.manifestPath, package.moduleId, package.pluginId, package.sha256);
        if (!loaded.hasValue()) return Result<void>::failure(loaded.error());
        return module::deleteQtPluginLocalData(loaded.value().generation, package.pluginId, configurations);
    };
    publishWorkbenchService(*kernel, workbenchServices_, providers_, workspaceDataUninstallKey, std::move(dataUninstall));
    const auto& package = bundled_.at(static_cast<int>(ProductRole::Extensions));
    try {
        extensionsInstance_ = mountProductService(package, profile_->plugin(ProductRole::Extensions),
                                                  workspaceExtensionsContract(), extensionsRuntime_);
        return extensionsInstance_->ready();
    }
    catch (const StartupError& error) { return failedTask(error.detail); }
}

/** @brief 确认无进行中的变更后，先断开桌面，再停止管理器。 */
Task<void> Workbench::stopWorkspaceExtensions()
{
    const auto allowed = checkRoleChange();
    if (!allowed.hasValue()) return failedTask(allowed.error());
    if (!extensionsInstance_ || !extensionControls())
        return failedTask(makeError(ErrorCode::DependencyMissing, "Extension manager is not active."));
    try {
        bool safe = false;
        withWorkspace(*kernel, workbenchServices_, [&](WorkspaceExtensionSession& manager) { safe = manager.canDetach(); });
        if (!safe) return failedTask(makeError(ErrorCode::ConfigConflict, "Extension manager has pending changes."));
    } catch (const StartupError& error) { return failedTask(error.detail); }
    Promise<void> reply;
    roleChange_ = reply.task();
    updateExtensions({});
    observeDelivery(extensionsInstance_->stop().thenOn(scheduler, [reply](const Result<CleanupReport>& stopped) {
        if (!stopped.hasValue() || !stopped.value().quiescent)
            reply.reject(incompleteCleanup(stopped, "Extension manager cleanup did not finish."));
        else reply.resolve();
    }), reply, "WORKBENCH_EXTENSIONS_STOP_DELIVERY_FAILED");
    return reply.task();
}

/** @brief 重新绑定原有工作区，绑定失败则停止新实例，允许后续重试。 */
Task<void> Workbench::resumeWorkspaceExtensions()
{
    const auto allowed = checkRoleChange();
    if (!allowed.hasValue()) return failedTask(allowed.error());
    if (!workspace_ || !extensionsInstance_ || extensionControls())
        return failedTask(makeError(ErrorCode::ConfigConflict, "No detached extension manager."));
    auto mounted = kernel->remount(*extensionsInstance_);
    if (!mounted.hasValue()) return failedTask(mounted.error());
    extensionsInstance_ = std::move(mounted).value();
    Promise<void> reply;
    roleChange_ = reply.task();
    observeDelivery(extensionsInstance_->ready().thenOn(scheduler, [this, reply](const Result<void>& ready) {
        const auto rollback = [this, reply](ErrorInfo error) {
            updateExtensions({});
            observeDelivery(extensionsInstance_->stop().thenOn(scheduler, [reply, error](const Result<CleanupReport>& stopped) {
                if (!stopped.hasValue() || !stopped.value().quiescent)
                    reply.reject(incompleteCleanup(stopped, "Failed extension manager did not stop."));
                else reply.reject(error);
            }), reply, "WORKBENCH_EXTENSIONS_ROLLBACK_DELIVERY_FAILED");
        };
        if (!ready.hasValue()) { rollback(ready.error()); return; }
        try {
            withWorkspace(*kernel, workbenchServices_, [this](WorkspaceExtensionSession& manager) {
                manager.setActiveLanguage(activeLanguage_);
                if (activeDesktop_ && desktopConfirmed_) manager.setActiveDesktop(*activeDesktop_);
                manager.bindWorkspace(workspace_);
            });
            auto controls = extensionControls();
            if (!controls) {
                rollback(makeError(ErrorCode::DependencyMissing, "Extension manager did not publish controls."));
                return;
            }
            updateExtensions(std::move(controls));
            reply.resolve();
        } catch (const StartupError& error) { rollback(error.detail); }
        catch (const std::exception& error) { rollback(makeError(ErrorCode::CallbackFailed, error.what())); }
        catch (...) { rollback(makeError(ErrorCode::CallbackFailed, "Extension manager failed to bind.")); }
    }), reply, "WORKBENCH_EXTENSIONS_RESUME_DELIVERY_FAILED");
    return reply.task();
}

void Workbench::openDesktop(const QString& workspaceDir, Promise<void> ready)
{
    try {
        const auto& slot = profile_->plugin(ProductRole::Desktop);
        const auto selected = checked(selection_.begin(safeDesktop_ || overlays_.isTrying(slot.moduleId)));
        auto package = bundled_.at(static_cast<int>(ProductRole::Desktop));
        if (selected == slot.moduleId) {
            if (defaultDesktopError_) throw StartupError(*defaultDesktopError_);
        } else {
            const auto installed = checked(catalog_->installed());
            const auto found = std::find_if(installed.cbegin(), installed.cend(), [&](const auto& item) {
                return item.moduleId == selected && item.kind == "desktop";
            });
            if (found == installed.cend())
                throw StartupError(makeError(ErrorCode::DependencyMissing, "Selected desktop is missing."));
            if (profile_->reserves(found->moduleId, found->pluginId) ||
                !supportsWorkbenchContract(*found, QStringLiteral(PLUGIN_RUNTIME_BUNDLE_CONTRACT)))
                throw StartupError(makeError(ErrorCode::AbiMismatch, "Selected desktop does not implement the workbench contract."));
            package = *found;
            const auto resources = catalog_->localizations(package);
            if (resources.hasValue()) package.defaultMessages = resources.value().value("en").toObject();
        }
        activeDesktop_ = package;
        if (selected != slot.moduleId && !package.defaultMessages.isEmpty()) {
            auto sources = QCoreApplication::instance()->property(plugin_runtime::detail::messageSourcesProperty).value<QJsonObject>();
            sources.insert(package.moduleId, package.defaultMessages);
            QCoreApplication::instance()->setProperty(plugin_runtime::detail::messageSourcesProperty, sources);
        }
        if (extensionControls()) withWorkspace(*kernel, workbenchServices_, [this](WorkspaceExtensionSession& manager) {
            manager.setActiveLanguage(activeLanguage_);
            if (session) manager.bindWorkspace(workspace_);
        });
        publishWorkbenchService<ui::LocalizationService>(*kernel, workbenchServices_, providers_, ui::localizationService,
            std::make_shared<WorkspaceLocalization>(workspace_, package, activeLanguage_, *catalog_));
        bootstrap_->translations = activeLanguage_.messages;
        const QDir workspace(QDir(workspaceDir).absolutePath());
        bootstrap_->workspaceLabel = workspace.dirName();
        if (bootstrap_->workspaceLabel.isEmpty())
            bootstrap_->workspaceLabel = QDir::toNativeSeparators(workspace.absolutePath());
        QLocale::setDefault(QLocale(activeLanguage_.locale));
        translator_ = std::make_unique<plugin_runtime::detail::DesktopMessageTranslator>(activeLanguage_.messages);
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
        observeDelivery(desktopInstance_->ready().thenOn(scheduler, [this, ready,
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
                if (!workspaceOpeningError_) {
                    const auto bound = bindDesktopWorkspace();
                    if (!bound.hasValue()) throw StartupError(desktopStartupError(bound.error()));
                }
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
        if (extensionControls()) withWorkspace(*kernel, workbenchServices_, [this](WorkspaceExtensionSession& workspace) {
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

/** @brief 读取和验证原工作区，失败保留原文并进入恢复。此处不依赖桌面或扩展管理器。 */
void Workbench::openWorkspace(const std::optional<QString>& manifestPath, const QString& workspaceDir)
{
    using namespace loader;
    if (closing() || !workspace_)
        throw StartupError(makeError(ErrorCode::ContextClosing, "Workbench closed during startup."));
    try {
        const auto selected = manifestPath ? std::optional{inspectConfiguredModule(*manifestPath, *profile_)} : std::nullopt;
        const QDir directory(workspaceDir);
        if (!directory.mkpath("."))
            throw StartupError(makeError(ErrorCode::ConfigIo, "Cannot create the selected workspace directory."));
        auto source = checked(readWorkspaceSource(directory,
            selected ? initialConfiguration(selected->pluginId.toStdString()) : emptyWorkspaceYaml));
        checked(checkWorkspaceIdentities(source.target, &*profile_));
        auto writer = std::make_shared<QtConfigurationWriter>(directory.absoluteFilePath("session.yaml"));
        checked(workspace_->open(source.target, selected, std::move(writer), std::move(source.disk), workspaceYamlLimits()));
        session = workspace_->session();
        initial_ = std::move(source.text);
    } catch (const StartupError& error) {
        workspaceOpeningError_ = error.detail;
        return;
    } catch (const std::exception& error) {
        workspaceOpeningError_ = makeError(ErrorCode::ConfigInvalid, error.what());
        return;
    }
}

Result<void> Workbench::bindDesktopWorkspace()
{
    const auto view = desktop();
    if (!view || !workspace_ || !session)
        return Result<void>::failure(makeError(ErrorCode::DependencyMissing, "Desktop or workspace unavailable."));
    std::vector<RuntimeId> protectedRuntimes;
    for (const auto& entry : workspace_->residents())
        protectedRuntimes.push_back(entry.second.outputSource.runtime);
    protectedRuntimes.push_back(desktopRuntime_);
    if (logRuntime_.valid()) protectedRuntimes.push_back(logRuntime_);
    if (extensionsRuntime_.valid()) protectedRuntimes.push_back(extensionsRuntime_);
    const auto current = session->snapshot();
    if (!current.hasValue()) return Result<void>::failure(current.error());
    const auto desired = current.value().coordinator.desired;
    return callDesktop([&] { return view->bindWorkspace(kernel, session,
        desired ? desired->source().normalizedYaml() : initial_, std::move(protectedRuntimes)); });
}

loader::AcceptedTarget Workbench::applyInitial()
{
    if (workspaceOpeningError_) throw StartupError(*workspaceOpeningError_);
    if (!session || initialApplied_)
        throw StartupError(makeError(ErrorCode::InvalidArgument, "Initial workspace target is unavailable or already applied."));
    auto target = checked(session->apply(checked(session->preview(initial_))));
    initialApplied_ = true;
    return target;
}

Result<void> Workbench::checkRoleChange() const
{
    if (!scheduler->isCurrentThread())
        return Result<void>::failure(makeError(ErrorCode::WrongThread, "Changing workbench roles requires the application thread."));
    if (closing() || !kernel || !session || !desktopConfirmed_ || (roleChange_ && !roleChange_->isReady()))
        return Result<void>::failure(makeError(ErrorCode::ContextClosing, "Workbench is starting, changing roles or closing."));
    return Result<void>::success();
}

Task<void> Workbench::stopDesktop()
{
    const auto allowed = checkRoleChange();
    if (!allowed.hasValue()) return failedTask(allowed.error());
    if (desktopDetached_) return completedTask();
    if (!desktopInstance_) return failedTask(makeError(ErrorCode::DependencyMissing, "No desktop is active."));
    const auto canDetach = [this] {
        const auto view = desktop();
        return view ? callDesktop([&] { return view->checkDetach(); }) : Result<void>::success();
    };
    const auto accepted = canDetach();
    if (!accepted.hasValue()) return failedTask(accepted.error());
    const auto snapshot = session->snapshot();
    if (!snapshot.hasValue()) return failedTask(snapshot.error());
    Promise<void> stopped;
    roleChange_ = stopped.task();
    const auto unload = [this, stopped] {
        observeDelivery(desktopInstance_->stop().thenOn(scheduler, [this, stopped](const Result<CleanupReport>& result) {
            if (!result.hasValue() || !result.value().quiescent) {
                stopped.reject(incompleteCleanup(result, "Desktop cleanup was incomplete."));
                return;
            }
            bootstrap_->window.reset();
            desktopDetached_ = true;
            stopped.resolve();
        }), stopped, "WORKBENCH_DESKTOP_STOP_DELIVERY_FAILED");
    };
    const auto& store = snapshot.value().store;
    if (store.dirty) {
        const auto saving = session->save(store.desiredRevision);
        if (!saving.hasValue()) stopped.reject(saving.error());
        else observeDelivery(saving.value().thenOn(scheduler, [this, unload, stopped, canDetach](const Result<loader::SaveReport>& saved) {
            if (!saved.hasValue()) { stopped.reject(saved.error()); return; }
            const auto& report = saved.value();
            if (report.outcome != loader::SaveOutcome::Written && report.outcome != loader::SaveOutcome::Unchanged) {
                stopped.reject(report.error.value_or(makeError(ErrorCode::ConfigIo, "Cannot save the workspace.")));
                return;
            }
            const auto latest = session->snapshot();
            if (!latest.hasValue()) { stopped.reject(latest.error()); return; }
            if (latest.value().store.dirty || latest.value().store.desiredRevision != report.revision) {
                stopped.reject(makeError(ErrorCode::ConfigConflict, "Workspace changed during save. Try again."));
                return;
            }
            const auto allowedNow = canDetach();
            if (!allowedNow.hasValue()) { stopped.reject(allowedNow.error()); return; }
            unload();
        }), stopped, "WORKBENCH_DESKTOP_SAVE_DELIVERY_FAILED");
    } else unload();
    return stopped.task();
}

Task<void> Workbench::resumeDesktop(std::function<void()> closeRequested)
{
    const auto allowed = checkRoleChange();
    if (!allowed.hasValue()) return failedTask(allowed.error());
    if (!desktopDetached_ || !desktopInstance_ || !closeRequested)
        return failedTask(makeError(ErrorCode::InvalidArgument, "Only a stopped desktop can be restored."));
    auto mounted = kernel->remount(*desktopInstance_);
    if (!mounted.hasValue()) return failedTask(mounted.error());
    desktopInstance_ = std::move(mounted).value();
    Promise<void> ready;
    roleChange_ = ready.task();
    observeDelivery(desktopInstance_->ready().thenOn(scheduler,
        [this, ready, request = std::move(closeRequested)](const Result<void>& started) {
            const auto visible = callDesktop([&] {
                if (!started.hasValue()) return started;
                if (closing()) return Result<void>::failure(makeError(ErrorCode::ContextClosing, "Workbench is closing."));
                const auto view = desktop();
                if (!view) return Result<void>::failure(makeError(ErrorCode::ActivationFailed, "Missing desktop window."));
                const auto bound = bindDesktopWorkspace();
                if (!bound.hasValue()) return bound;
                const auto installed = view->onCloseRequested(request);
                if (!installed.hasValue()) return installed;
                const auto shown = view->show();
                if (!shown.hasValue()) return shown;
                return view->isVisible() ? Result<void>::success()
                    : Result<void>::failure(makeError(ErrorCode::ActivationFailed, "Restored desktop is not visible."));
            });
            if (visible.hasValue()) {
                desktopDetached_ = false;
                ready.resolve();
                return;
            }
            observeDelivery(desktopInstance_->stop().thenOn(scheduler,
                [this, ready, error = visible.error()](const Result<CleanupReport>& cleanup) {
                    if (!cleanup.hasValue() || !cleanup.value().quiescent) {
                        ready.reject(incompleteCleanup(cleanup, "Failed desktop did not stop."));
                        return;
                    }
                    bootstrap_->window.reset();
                    ready.reject(error);
                }), ready, "WORKBENCH_DESKTOP_ROLLBACK_DELIVERY_FAILED");
        }), ready, "WORKBENCH_DESKTOP_RESUME_DELIVERY_FAILED");
    return ready.task();
}

Task<void> Workbench::stopLogs()
{
    const auto allowed = checkRoleChange();
    if (!allowed.hasValue()) return failedTask(allowed.error());
    if (!logInstance_ || !runLog_) return completedTask();
    Promise<void> stopped;
    roleChange_ = stopped.task();
    // 先写入最后一条宿主记录，桌面随后从归档领取内存输出的起始序号。
    const auto marker = writeOutput("WORKBENCH_LOGS_STOPPING", ui::OutputLevel::Info, {{}, "WORKBENCH_LOGS_STOPPING"});
    if (!marker.hasValue()) {
        stopped.reject(marker.error());
        return stopped.task();
    }
    if (const auto view = desktop()) {
        const auto detached = callDesktop([&] { return view->setArchive({}); });
        if (!detached.hasValue()) {
            stopped.reject(detached.error());
            return stopped.task();
        }
    }
    bootstrap_->archive.reset();
    // 从交接到停止回执期间，工作台不能再向旧运行分配输出号。
    auto ending = std::move(runLog_);
    observeDelivery(logInstance_->stop().thenOn(scheduler,
        [ending = std::move(ending), stopped](const Result<CleanupReport>& result) {
            const bool clean = result.hasValue() && result.value().quiescent;
            const auto archived = finishArchive(*ending, clean);
            if (!clean) stopped.reject(incompleteCleanup(result, "Logs cleanup was incomplete."));
            else if (!archived.hasValue()) stopped.reject(archived.error());
            else stopped.resolve();
        }), stopped, "WORKBENCH_LOGS_STOP_DELIVERY_FAILED");
    return stopped.task();
}

Task<void> Workbench::resumeLogs()
{
    const auto allowed = checkRoleChange();
    if (!allowed.hasValue()) return failedTask(allowed.error());
    if (runLog_) return completedTask();
    if (!logInstance_) return failedTask(makeError(ErrorCode::DependencyMissing, "No verified log module is available."));
    auto mounted = kernel->remount(*logInstance_);
    if (!mounted.hasValue()) return failedTask(mounted.error());
    logInstance_ = std::move(mounted).value();
    Promise<void> ready;
    roleChange_ = ready.task();
    observeDelivery(logInstance_->ready().thenOn(scheduler, [this, ready](const Result<void>& started) {
        const auto bound = callDesktop([&] {
            if (!started.hasValue()) return started;
            auto captured = captureLogOwner();
            if (!captured.hasValue()) return captured;
            if (const auto view = desktop()) return view->setArchive(bootstrap_->archive.lock());
            return Result<void>::success();
        });
        if (bound.hasValue()) {
            const auto marker = writeOutput("WORKBENCH_LOGS_RESUMED", ui::OutputLevel::Info, {{}, "WORKBENCH_LOGS_RESUMED"});
            if (!marker.hasValue()) ready.reject(marker.error());
            else ready.resolve();
            return;
        }
        bootstrap_->archive.reset();
        observeDelivery(logInstance_->stop().thenOn(scheduler,
            [this, ready, error = bound.error()](const Result<CleanupReport>& stopped) {
                if (!stopped.hasValue() || !stopped.value().quiescent) {
                    ready.reject(incompleteCleanup(stopped, "Failed logs did not stop."));
                    return;
                }
                if (runLog_) (void)finishArchive(*runLog_, false);
                runLog_.reset();
                ready.reject(error);
            }), ready, "WORKBENCH_LOGS_ROLLBACK_DELIVERY_FAILED");
    }), ready, "WORKBENCH_LOGS_RESUME_DELIVERY_FAILED");
    return ready.task();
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
    if (roleChange_ && !roleChange_->isReady()) {
        if (cancelUpdate_) cancelUpdate_();
        observeDelivery(roleChange_->thenOn(scheduler, [this](const Result<void>&) { prepareClose(); }),
                        closed_, "WORKBENCH_ROLE_DRAIN_DELIVERY_FAILED");
    } else prepareClose();
    return settled;
}

void Workbench::prepareClose()
{
    if (!session) {
        finishClosePreparation();
        return;
    }
    auto prepared = loader::detail::SessionClosePreparation::begin(*session);
    if (!prepared.hasValue()) {
        cancelClosePreparation(prepared.error());
        return;
    }
    closePreparation_ = std::make_unique<loader::detail::SessionClosePreparation>(std::move(prepared).value());
    observeDelivery(closePreparation_->saved().thenOn(scheduler, [this](const Result<void>& saved) {
        if (!saved.hasValue()) cancelClosePreparation(saved.error());
        else finishClosePreparation();
    }), closed_, "WORKBENCH_CLOSE_PREPARATION_DELIVERY_FAILED");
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
        bootstrap_->window.reset();
        closeKernel();
    }), closed_, "WORKBENCH_DESKTOP_CLEANUP_DELIVERY_FAILED");
}

void Workbench::closeKernel()
{
    updateExtensions({});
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
        logInstance_.reset();
        workspace_.reset();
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
