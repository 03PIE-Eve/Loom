/** @file workspace.cpp
 * @brief 工作区运行目录和配置会话的长期所有者，隔离管理器代次与业务实例。
 */
#include <plugin_runtime/host/workspace.hpp>
#include "diagnostics.hpp"
#include "session_commit_p.hpp"
#include "startup_result.hpp"
#include "desktop_text.hpp"
#include <algorithm>
#include <set>

namespace plugin_runtime::workbench {
using extensions::Package;
namespace {
/** @brief 驱动尚未交给会话时不允许接收管理请求。 */
ErrorInfo noWorkspace()
{
    return makeError(ErrorCode::ContextClosing, "Workspace session unavailable.");
}

}

HostWorkspace::HostWorkspace(std::shared_ptr<IScheduler> scheduler, std::shared_ptr<Kernel> kernel,
                             std::shared_ptr<extensions::ICatalog> catalog, std::unique_ptr<WorkspacePurgeRegistry> protection,
                             Load load, Log log,
                             QVector<Package> bundled, extensions::Language language, WorkspacePolicy policy)
    : scheduler_(std::move(scheduler)), kernel_(std::move(kernel)), catalog_(std::move(catalog)),
      protection_(std::move(protection)), load_(std::move(load)), log_(std::move(log)), bundled_(std::move(bundled)), language_(std::move(language)),
      policy_(std::move(policy)), lifecycle_(kernel_, scheduler_, [this](const std::string& id) { return readState(id); })
{
    lifecycle_.setDiagnostics(policy_.diagnostics);
    if (policy_.contract.isEmpty()) policy_.contract = QStringLiteral(PLUGIN_RUNTIME_BUNDLE_CONTRACT);
}

Result<loader::ConfiguredPlugin> HostWorkspace::registerPackage(const Package& package, const std::string& alias,
                                                              extensions::ExtensionSource source)
{
    using Output = Result<loader::ConfiguredPlugin>;
    if (!workspacePackage(package) || package.moduleId.isEmpty() || package.pluginId.isEmpty() ||
        (alias != "extension" && alias != package.moduleId.toStdString()) ||
        installationIdentity(bundled_, package.moduleId, package.pluginId))
        return Output::failure(makeError(ErrorCode::ConfigInvalid, "Invalid or protected workspace package identity."));
    const auto plugin = package.pluginId.toStdString();
    const auto previous = resident_.find(package.moduleId);
    if (previous != resident_.end()) {
        const auto& active = previous->second;
        if (active.package.pluginId != package.pluginId || active.package.sha256 != package.sha256 ||
            active.package.localizationHash != package.localizationHash ||
            active.definition.configuration.module.alias != alias ||
            active.package.packageHash.isEmpty() != package.packageHash.isEmpty())
            return Output::failure(makeError(ErrorCode::ConfigConflict, "Existing runtime requires controlled replacement."));
        return Output::success(active.definition);
    }
    auto loading = load_(package, source);
    if (!loading.hasValue()) return Output::failure(loading.error());
    auto loaded = std::move(loading).value();
    auto object = [](const std::string& config) {
        return !config.empty() && config.front() == '{' ? Result<void>::success() :
            Result<void>::failure(makeError(ErrorCode::ConfigInvalid, "Extension configuration must be an object."));
    };
    std::vector<loader::InjectSpec> required;
    for (const auto& service : loaded.runtime.requirements())
        required.push_back({service.key.name, service.key.interfaceMajor, service.minimumMinor, service.capabilities});
    loader::ConfiguredPlugin definition{{plugin, std::move(required), object, {alias, "module.json"}},
                                         std::move(loaded.runtime)};
    resident_.emplace(package.moduleId, HostResident{package, definition, std::move(loaded.source),
                                                   packageLocalization(package, language_, *catalog_)});
    return Output::success(std::move(definition));
}

Result<void> HostWorkspace::open(const loader::ParsedConfiguration& target, const std::optional<Package>& developer,
                                 std::shared_ptr<loader::IConfigurationWriter> writer,
                                 loader::ConfigurationFileSnapshot baseline, loader::YamlLimits limits)
{
    if (driver_ || !scheduler_ || !scheduler_->isCurrentThread() || !kernel_ || !catalog_ || !load_ || !writer ||
        !protection_ || !protection_->active() || !target.isValid())
        return Result<void>::failure(makeError(ErrorCode::InvalidArgument, "Invalid workspace initialization."));
    try {
        const auto tracked = protection_->track(QString::fromStdString(baseline.version.path));
        scopeRecorded_ = tracked.hasValue();
        if (!scopeRecorded_ && log_)
            log_(tracked.error().message, ui::OutputLevel::Warning, {{}, "EXTENSION_DATA_SCOPE_UNAVAILABLE"});
        std::vector<loader::ConfiguredPlugin> present;
        std::set<std::string> known;
        if (developer) {
            present.push_back(checked(registerPackage(*developer, "extension", extensions::ExtensionSource::DevelopmentManifest)));
            known.insert(developer->pluginId.toStdString());
        }
        const auto installed = catalog_->installed();
        if (!installed.hasValue()) {
            if (log_) log_(installed.error().message, ui::OutputLevel::Error, {{}, "EXTENSION_CATALOG_UNAVAILABLE"});
        } else {
            const auto& entries = target.structure().entries();
            for (const auto& package : installed.value()) {
                const auto id = package.pluginId.toStdString();
                if (!workspacePackage(package) || known.count(id)) continue;
                const auto ref = std::find_if(entries.begin(), entries.end(), [&](const auto& row) {
                    return row.second.plugin == id;
                });
                if (ref == entries.end()) continue;
                auto loaded = registerPackage(package, ref->second.module, extensions::ExtensionSource::InstalledPackage);
                if (loaded.hasValue()) {
                    present.push_back(std::move(loaded).value());
                    known.insert(id);
                } else if (log_) {
                    log_(loaded.error().message, ui::OutputLevel::Error, {{}, "EXTENSION_LOAD_FAILED"});
                }
            }
        }
        auto definitions = checked(loader::ConfigurationDefinitions::create(std::move(present)));
        driver_ = loader::KernelReconcileDriver::configured(scheduler_, kernel_, definitions);
        for (const auto& row : target.structure().entries()) {
            const auto& entry = row.second;
            if (known.count(entry.plugin) || entry.module == "builtin") continue;
            if (target.structure().modules().at(entry.module) != "module.json")
                return Result<void>::failure(makeError(ErrorCode::ConfigInvalid, "Workspace extension manifest must be module.json."));
            checked(driver_->setPluginAvailability(entry.plugin, {entry.module, "module.json"}, {}));
            known.insert(entry.plugin);
            if (log_) log_(workspaceText("extensions.missingWorkspaceExtension").arg(QString::fromStdString(entry.plugin)).toStdString(),
                           ui::OutputLevel::Warning, {{}, "EXTENSION_MISSING"});
        }
        checked(driver_->configurationDefinitions()->validate(target));
        session_ = std::make_shared<loader::ConfigurationSession>(scheduler_, driver_, std::move(writer),
                                                                   std::move(baseline), limits);
        if (!policy_.diagnostics.expired()) {
            loader::detail::SessionCommitAccess::observePlans(*session_, [weak = weak_from_this()](
                OperationId operation, ConfigRevision revision, const Result<loader::PlanReport>& result) {
                if (const auto owner = weak.lock()) owner->recordPlan(operation, revision, result);
            });
        }
        return Result<void>::success();
    } catch (const StartupError& error) {
        return Result<void>::failure(error.detail);
    } catch (const std::exception& error) {
        return Result<void>::failure(makeError(ErrorCode::ConfigInvalid, error.what()));
    }
}

void HostWorkspace::recordPlan(OperationId operation, ConfigRevision revision, const Result<loader::PlanReport>& result) const
{
    const auto diagnostics = policy_.diagnostics.lock();
    if (!diagnostics) return;
    const auto write = [&](OperationId runtime, InstanceId instance, std::optional<ErrorCode> code) {
        // 独立桌面编辑没有外层事务号，直接沿用实际内核操作。无实例时只保留修订。
        diagnostics->receipt(host::DiagnosticAction::Configuration, operation.valid() ? operation : runtime,
                             operation.valid() ? runtime : OperationId{}, revision, code, instance);
    };
    if (!result.hasValue() || !result.value().errors.empty()) {
        const auto& error = result.hasValue() ? result.value().errors.front() : result.error();
        return write(error.operation, error.instance.value_or(InstanceId{}), error.code);
    }
    const auto& plan = result.value();
    if (plan.outcome == loader::PlanOutcome::Cancelled || plan.outcome == loader::PlanOutcome::Superseded)
        return write({}, {}, ErrorCode::OperationCancelled);
    if (plan.entries.empty()) return write({}, {}, {});
    const auto state = snapshot();
    if (!state.hasValue() || state.value().coordinator.desiredRevision != revision)
        return write({}, {}, {});
    // 路径只用于内存匹配。后台已重试或换代的实例不能归到旧计划的等待或激活动作。
    std::map<std::string, loader::EntryStatus> changed;
    for (const auto& entry : plan.entries) {
        if (entry.status == loader::EntryStatus::Applied || entry.status == loader::EntryStatus::Pending)
            changed.emplace(entry.operation.path, entry.status);
    }
    bool recorded = false;
    for (const auto& entry : state.value().coordinator.running) {
        const auto found = changed.find(entry.path);
        if (found == changed.end() || !entry.instance.valid()) continue;
        const auto instance = kernel_->findInstance(entry.instance);
        if (!instance.hasValue()) continue;
        const auto active = instance.value().operation();
        if (!active.hasValue()) continue;
        const auto target = active.value().target.tryResult();
        if (!target || !target->hasValue()) continue;
        const auto expected = found->second == loader::EntryStatus::Pending ?
            StableOutcome::PendingMissingDependency : StableOutcome::Active;
        if (target->value().outcome != expected) continue;
        write(active.value().id, entry.instance, {});
        recorded = true;
    }
    if (!recorded) write({}, {}, {});
}

std::optional<HostResident> HostWorkspace::resident(const QString& moduleId) const
{
    const auto it = resident_.find(moduleId);
    if (it == resident_.end()) return std::nullopt;
    return it->second;
}

module::OriginLookup HostWorkspace::originLookup() const
{
    return [weak = weak_from_this()](const Context& actor) -> std::optional<module::ModuleRuntimeOrigin> {
        const auto host = weak.lock();
        const auto source = actor.source();
        if (!host || !source.hasValue() || source.value().replacement ||
            !host->kernel_->findInstance(source.value().instance).hasValue()) return {};
        for (const auto& entry : host->resident_) {
            const auto& record = entry.second;
            if (record.definition.runtime.id() != source.value().runtime || record.package.packageHash.isEmpty()) continue;
            const auto& origin = record.outputSource;
            return module::ModuleRuntimeOrigin{origin.runtime, origin.generation, origin.moduleId, origin.pluginId};
        }
        return {};
    };
}

std::map<QString, WorkspaceResident> HostWorkspace::residents() const
{
    std::map<QString, WorkspaceResident> values;
    for (const auto& entry : resident_)
        values.emplace(entry.first, WorkspaceResident{entry.second.package, entry.second.outputSource});
    return values;
}

ui::Localization HostWorkspace::localization(const QString& moduleId) const
{
    const auto it = resident_.find(moduleId);
    return it == resident_.end() ? ui::Localization{language_.locale, {}} : it->second.localization;
}

Result<void> HostWorkspace::publishReplacement(RuntimeId expected, Package package, loader::ConfiguredPlugin next,
                                               ui::ExtensionOutputSource outputSource)
{
    const auto it = resident_.find(package.moduleId);
    const auto moduleId = package.moduleId.toStdString();
    const auto plugin = package.pluginId.toStdString();
    if (!session_ || !scheduler_->isCurrentThread() || it == resident_.end() ||
        it->second.definition.runtime.id() != expected || next.runtime.id() == expected ||
        it->second.package.pluginId != package.pluginId || next.configuration.id != plugin ||
        next.configuration.module.alias != it->second.definition.configuration.module.alias ||
        outputSource.moduleId != moduleId || outputSource.pluginId != plugin || outputSource.runtime != next.runtime.id() ||
        outputSource.moduleVersion != package.version.toStdString() || !outputSource.generation.valid())
        return Result<void>::failure(makeError(ErrorCode::ConfigConflict, "Replacement does not match the current workspace runtime."));
    const auto state = kernel_->snapshot();
    if (!state.hasValue()) return Result<void>::failure(state.error());
    if (std::none_of(state.value().names.begin(), state.value().names.end(), [&](const auto& item) {
        return item.name == plugin && item.id == next.runtime.id();
    })) return Result<void>::failure(makeError(ErrorCode::ConfigConflict, "Replacement runtime has not committed."));
    auto localization = packageLocalization(package, language_, *catalog_);
    it->second = {std::move(package), std::move(next), std::move(outputSource), std::move(localization)};
    return Result<void>::success();
}

Result<loader::PluginModule> HostWorkspace::attach(const Package& package, const std::string& alias)
{
    using Output = Result<loader::PluginModule>;
    if (!session_ || !scheduler_->isCurrentThread()) return Output::failure(noWorkspace());
    auto result = registerPackage(package, alias, extensions::ExtensionSource::InstalledPackage);
    if (!result.hasValue()) return Output::failure(result.error());
    auto definition = std::move(result).value();
    auto location = definition.configuration.module;
    const auto plugin = definition.configuration.id;
    if (!module(plugin).hasValue()) {
        const auto admitted = driver_->setPluginAvailability(plugin, location, std::move(definition));
        if (!admitted.hasValue()) return Output::failure(admitted.error());
    }
    return Output::success(std::move(location));
}

Result<loader::PluginModule> HostWorkspace::module(const std::string& plugin) const
{
    if (!session_) return Result<loader::PluginModule>::failure(noWorkspace());
    return driver_->configurationDefinitions()->module(plugin);
}

Result<void> HostWorkspace::setAvailable(const std::string& plugin, loader::PluginModule location, bool enabled)
{
    if (!session_) return Result<void>::failure(noWorkspace());
    if (!enabled) return driver_->setPluginAvailability(plugin, std::move(location), {});
    const auto it = std::find_if(resident_.begin(), resident_.end(), [&](const auto& row) {
        return row.second.definition.configuration.id == plugin;
    });
    if (it == resident_.end())
        return Result<void>::failure(makeError(ErrorCode::ConfigConflict, "Workspace runtime is not registered."));
    return driver_->setPluginAvailability(plugin, std::move(location), it->second.definition);
}

Result<std::shared_ptr<WorkspacePurgeRegistry::Purge>> HostWorkspace::planDataRemoval(const Package& package) const
{
    using Output = Result<std::shared_ptr<WorkspacePurgeRegistry::Purge>>;
    if (!tracksDataRemoval() || !scheduler_->isCurrentThread()) return Output::failure(noWorkspace());
    const auto state = session_->snapshot();
    if (!state.hasValue()) return Output::failure(state.error());
    const auto& coordinator = state.value().coordinator;
    const auto& baseline = state.value().store.baseline;
    if (!coordinator.desired || coordinator.activeRevision || !baseline)
        return Output::failure(makeError(ErrorCode::ConfigConflict, "Workspace is not ready for data removal."));
    auto plan = protection_->plan(package, coordinator.desired->source(), baseline->version);
    if (!plan.hasValue()) return Output::failure(plan.error());
    return Output::success(std::make_shared<WorkspacePurgeRegistry::Purge>(std::move(plan).value()));
}

Result<loader::SessionSnapshot> HostWorkspace::snapshot() const
{
    if (!session_) return Result<loader::SessionSnapshot>::failure(noWorkspace());
    return session_->snapshot();
}

Result<loader::AcceptedTarget> HostWorkspace::apply(const loader::ParsedConfiguration& target)
{
    if (!session_) return Result<loader::AcceptedTarget>::failure(noWorkspace());
    const auto draft = session_->preview(target.normalizedYaml());
    if (!draft.hasValue()) return Result<loader::AcceptedTarget>::failure(draft.error());
    return session_->apply(draft.value());
}

Result<Task<loader::SaveReport>> HostWorkspace::save(std::uint64_t revision)
{
    if (!session_) return Result<Task<loader::SaveReport>>::failure(noWorkspace());
    return session_->save(revision);
}
}
