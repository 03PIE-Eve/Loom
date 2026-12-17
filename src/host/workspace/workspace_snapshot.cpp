/** @file workspace_snapshot.cpp
 * @brief 从同一批目录、会话、工厂与内核读取结果构造插件快照，不把配置条目当作运行实例。
 */
#include <plugin_runtime/host/workspace.hpp>
#include <QFileInfo>

namespace plugin_runtime::workbench {
namespace {
using namespace host;

/** @brief 退役中的实例不再对外承诺运行版本。 */
Running phase(const InstanceSnapshot& instance)
{
    if (instance.quarantined || instance.deliveryBlocked) return Running::Failed;
    if (instance.stopping || instance.finalizing) return Running::Draining;
    switch (instance.state) {
    case InstanceState::Pending: return Running::Pending;
    case InstanceState::Loading: return Running::Starting;
    case InstanceState::Active: return Running::Active;
    case InstanceState::Unloading: return Running::Draining;
    case InstanceState::Failed: return Running::Failed;
    case InstanceState::Disposed: return Running::Stopped;
    }
    return Running::Failed;
}

/** @brief 保留每个真实实例；混合态下仍以活动代次为运行版本的依据。 */
void addInstance(PluginSnapshot& state, const InstanceSnapshot& instance, const HostResident& resident)
{
    const auto running = phase(instance);
    state.running = state.instances.empty() || state.running == running ? running : Running::Mixed;
    if (running == Running::Active && resident.outputSource.runtime == instance.runtime &&
        resident.outputSource.generation.valid())
        state.runningVersion = resident.outputSource.moduleVersion;
    if (instance.quarantined || instance.deliveryBlocked) state.resources = ResourceState::CleanupFailed;
    if (running == Running::Draining && state.resources != ResourceState::CleanupFailed)
        state.resources = ResourceState::Draining;
    if (instance.state == InstanceState::Failed) state.canRecover = true;
    if (instance.failure) state.diagnostics.push_back(*instance.failure);
    state.instances.push_back(instance);
}
} // namespace

Result<WorkspaceInventory> HostWorkspace::collect(const QString& requested) const
{
    using Output = Result<WorkspaceInventory>;
    const auto session = snapshot();
    if (!session.hasValue()) return Output::failure(session.error());
    const auto& view = session.value();
    const auto& coordinator = view.coordinator;
    const auto& target = coordinator.desired;
    if (coordinator.runningError) return Output::failure(*coordinator.runningError);
    WorkspaceInventory result;
    auto installed = catalog_->installed(&result.language);
    if (!installed.hasValue()) return Output::failure(installed.error());
    result.installed = std::move(installed).value();
    const auto kernel = kernel_->snapshot(KernelView::Tree);
    if (!kernel.hasValue()) return Output::failure(kernel.error());

    std::map<std::string, QString> modules;
    std::map<RuntimeId, const HostResident*> origins;
    if (!requested.isEmpty()) result.states.try_emplace(requested);
    for (const auto& package : result.installed) {
        auto& state = result.states[package.moduleId];
        state.pluginId = package.pluginId.toStdString();
        state.installation = Installation::Installed;
        state.installedVersion = package.version.toStdString();
        state.installedHash = package.packageHash.toStdString();
        state.canRecreate = package.lifecycle == "recreate" || package.lifecycle == "replaceWhenIdle";
        if (workspacePackage(package)) {
            modules.emplace(state.pluginId, package.moduleId);
            state.missingFile = !package.manifestPath.isEmpty() && !QFileInfo::exists(package.manifestPath);
        }
        const auto live = resident_.find(package.moduleId);
        if (live != resident_.end() && !matchesRunningPackage(live->second.package, package)) {
            state.update = UpdateState::RestartRequired;
            state.nextVersion = state.installedVersion;
        }
    }
    for (const auto& entry : resident_) {
        const auto& resident = entry.second;
        auto& state = result.states[entry.first];
        state.pluginId = resident.definition.configuration.id;
        modules.emplace(state.pluginId, entry.first);
        state.runtime = resident.definition.runtime.id();
        state.generation = resident.outputSource.generation;
        state.resources = ResourceState::Resident;
        origins.emplace(state.runtime, &resident);
    }
    if (target) {
        for (const auto& row : target->source().structure().entries()) {
            const auto& entry = row.second;
            if (entry.module == "builtin") continue;
            const auto known = modules.find(entry.plugin);
            const auto id = known != modules.end() ? known->second :
                QString::fromStdString(entry.module == "extension" ? "extension/" + entry.plugin : entry.module);
            auto& state = result.states[id];
            if (!state.pluginId.empty() && state.pluginId != entry.plugin) state.blocked = true;
            state.pluginId = entry.plugin;
            const auto intent = entry.effectiveDisabled ? Enablement::Disabled : Enablement::Enabled;
            if (!state.configured) state.enablement = intent;
            else if (state.enablement != intent) state.enablement = Enablement::Mixed;
            ++state.configured;
            state.unavailable = target->pluginUnavailable(entry.plugin);
        }
    }
    for (const auto& instance : kernel.value().instances) {
        const auto it = origins.find(instance.runtime);
        if (it != origins.end()) addInstance(result.states.at(it->second->package.moduleId), instance, *it->second);
    }
    for (auto& row : result.states) {
        auto& state = row.second;
        state.moduleId = row.first.toStdString();
        state.revision = coordinator.desiredRevision;
        state.busy = coordinator.activeRevision.has_value() || view.store.writing || view.store.queuedWrites != 0;
        state.blocked = state.blocked || !target || view.closing || coordinator.unsafe || view.store.external ||
                        view.deliveryBlocked || state.resources == ResourceState::CleanupFailed;
        const bool available = !state.blocked && !state.missingFile && !state.unavailable &&
            state.installation == Installation::Installed && state.update != UpdateState::RestartRequired &&
            (state.enablement == Enablement::Enabled || state.enablement == Enablement::Mixed);
        state.canRecreate = state.canRecreate && available && state.runningVersion.has_value();
        state.canRecover = state.canRecover && available;
    }
    return Output::success(std::move(result));
}

Result<host::PluginSnapshot> HostWorkspace::readState(const std::string& id) const
{
    const auto key = QString::fromStdString(id);
    auto all = collect(key);
    if (!all.hasValue()) return Result<host::PluginSnapshot>::failure(all.error());
    return Result<host::PluginSnapshot>::success(std::move(all.value().states.at(key)));
}

Result<host::PluginSnapshot> HostWorkspace::inspect(const QString& moduleId) const
{
    auto state = lifecycle_.inspect(moduleId.toStdString());
    if (state.hasValue()) lifecycle_.describe(state.value());
    return state;
}

Result<WorkspaceInventory> HostWorkspace::inventory() const
{
    auto all = collect();
    if (all.hasValue())
        for (auto& entry : all.value().states) lifecycle_.describe(entry.second);
    return all;
}
} // namespace plugin_runtime::workbench
