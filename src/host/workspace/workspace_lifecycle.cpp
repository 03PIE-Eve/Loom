/** @file workspace_lifecycle.cpp
 * @brief 工作区级生命周期准入和调度。用户确认的内容与执行前核验共用同一份计划。
 */
#include <plugin_runtime/host/workspace.hpp>
#include "package_compatibility.hpp"
#include "startup_result.hpp"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDataStream>
#include <QTimer>

namespace plugin_runtime::workbench {
namespace {
using namespace host;

/** @brief 固定审阅对象和影响范围。忙闲状态允许变化，影响实例和实际版本不允许变化。 */
QString fingerprint(const WorkspaceChange& change, const host::OperationPreview& preview)
{
    QByteArray bytes;
    QDataStream stream(&bytes, QIODevice::WriteOnly);
    stream.setVersion(QDataStream::Qt_5_15);
    const auto& target = preview.before;
    stream << quint32(change.action) << quint32(change.removal) << quint32(preview.request.mode)
           << quint32(target.installation) << quint32(target.enablement) << quint64(target.configured)
           << QByteArray::fromStdString(preview.request.moduleId)
           << QByteArray::fromStdString(preview.request.candidateHash)
           << QByteArray::fromStdString(target.pluginId) << QByteArray::fromStdString(target.installedHash)
           << target.missingFile << target.unavailable << QByteArray::fromStdString(target.installedVersion)
           << QByteArray::fromStdString(target.runningVersion.value_or(std::string{}))
           << quint64(target.runtime.value()) << quint64(target.generation.value()) << quint64(target.revision);
    for (const auto& package : change.packages)
        stream << package.moduleId << package.archiveHash << package.installedHash.value_or(QString{}) << package.reuse;
    for (const auto& member : preview.affected) {
        stream << quint64(member.instance.value()) << quint64(member.runtime.value())
               << quint64(member.parent.value()) << quint64(member.epoch) << quint64(member.revision)
               << quint32(member.state);
    }
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

} // namespace

Result<host::OperationPreview> HostWorkspace::plan(const WorkspaceChange& change) const
{
    using Output = Result<OperationPreview>;
    if (!scheduler_->isCurrentThread())
        return Output::failure(makeError(ErrorCode::WrongThread, "Workspace operation requires owner"));
    if (policy_.admit) {
        const auto allowed = policy_.admit();
        if (!allowed.hasValue()) return Output::failure(allowed.error());
    }
    const auto reject = [] {
        return Output::failure(makeError(ErrorCode::ConfigConflict, "Package or workspace changed. Review the operation again."));
    };
    const auto action = change.action;
    LifecycleRequest request{action, change.moduleId.toStdString(), {}};
    const bool installing = action == Action::Install || action == Action::Update;
    if (change.moduleId.isEmpty() || installing != change.candidate.has_value() ||
        installing != !change.packages.empty() || (action != Action::Uninstall && change.removal != Removal::Keep))
        return reject();
    if (installing) {
        const auto& next = *change.candidate;
        const auto& review = change.packages.front();
        if (next.moduleId != change.moduleId || review.moduleId != change.moduleId ||
            next.packageHash != review.archiveHash || review.installedHash != change.installedHash ||
            review.reuse || !supportsWorkbenchContract(next, policy_.contract) ||
            installationIdentity(bundled_, next.moduleId, next.pluginId)) return reject();
        request.candidateHash = next.packageHash.toStdString();
        request.candidateVersion = next.version.toStdString();
        const auto live = resident_.find(change.moduleId);
        if (live != resident_.end() && !matchesRunningPackage(live->second.package, next)) {
            const auto& previous = live->second.package;
            const auto mode = installedUpdateMode(previous, next, policy_.contract);
            if (mode == InstalledUpdateMode::Conflict) return reject();
            if (action == Action::Update && mode == InstalledUpdateMode::WhenIdle) {
                if (change.installedHash != previous.packageHash || change.packages.size() != 1 || !policy_.replace)
                    return reject();
                request.mode = ApplyMode::WhenIdle;
            } else request.mode = ApplyMode::OnRestart;
        }
    }
    auto preview = lifecycle_.preview(request);
    if (!preview.hasValue()) return preview;
    const auto& before = preview.value().before;
    const bool present = before.installation == Installation::Installed;
    if (before.installedHash != change.installedHash.toStdString() ||
        installationIdentity(bundled_, change.moduleId, QString::fromStdString(before.pluginId))) return reject();
    switch (action) {
    case Action::Install:
        if (present) return reject();
        break;
    case Action::Update:
        if (!present) return reject();
        break;
    case Action::Uninstall:
        if (!present && (change.removal != Removal::References || !before.configured || !before.unavailable))
            return reject();
        break;
    case Action::Recreate:
        if (!before.canRecreate) return reject();
        break;
    case Action::Recover:
        if (!before.canRecover) return reject();
        break;
    case Action::Enable:
    case Action::Disable:
        if (!present || before.update == UpdateState::RestartRequired || before.missingFile) return reject();
        break;
    default: return reject();
    }
    return preview;
}

Result<WorkspacePreview> HostWorkspace::preview(const WorkspaceChange& change) const
{
    using Output = Result<WorkspacePreview>;
    if (changing())
        return Output::failure(makeError(ErrorCode::ConfigConflict, "A workspace operation is still running."));
    const auto reviewed = plan(change);
    if (!reviewed.hasValue()) return Output::failure(reviewed.error());
    const auto& scope = reviewed.value();
    WorkspacePreview impact{scope.request.mode, fingerprint(change, scope), {}, scope.waiting};
    if (!scope.affected.empty()) {
        const auto actual = kernel_->snapshot();
        if (!actual.hasValue()) return Output::failure(actual.error());
        const auto& names = actual.value().names;
        for (const auto& member : scope.affected) {
            const auto name = std::find_if(names.begin(), names.end(), [&](const auto& entry) {
                return entry.id == member.runtime;
            });
            const auto label = name == names.end() ? QString::number(member.runtime.value())
                                                   : QString::fromStdString(name->name);
            impact.instances.append(QStringLiteral("%1 · #%2").arg(label).arg(member.instance.value()));
        }
    }
    return Output::success(std::move(impact));
}

Result<OperationId> HostWorkspace::submit(WorkspaceChange change, const QString& expected)
{
    using Output = Result<OperationId>;
    if (changing())
        return Output::failure(makeError(ErrorCode::ConfigConflict, "A workspace operation is still running."));
    auto confirmed = plan(change);
    if (!confirmed.hasValue()) return Output::failure(confirmed.error());
    if (weak_from_this().expired() || expected != fingerprint(change, confirmed.value()))
        return Output::failure(makeError(ErrorCode::ConfigConflict, "Review the new lifecycle preview."));
    auto execute = [this, intent = std::move(change)](const OperationPreview& fresh) {
        return start(intent, fresh);
    };
    auto id = lifecycle_.submit(confirmed.value(), std::move(execute));
    if (id.hasValue()) schedule(id.value());
    return id;
}

void HostWorkspace::schedule(OperationId id)
{
    QTimer::singleShot(15, QCoreApplication::instance(), [weak = weak_from_this(), id] {
        const auto workspace = weak.lock();
        if (!workspace || workspace->current() != id) return;
        const auto advanced = workspace->lifecycle_.advance();
        if (advanced.hasValue() && workspace->current() == id) workspace->schedule(id);
    });
}
} // namespace plugin_runtime::workbench
