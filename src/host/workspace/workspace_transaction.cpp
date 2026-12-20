/** @file workspace_transaction.cpp
 * @brief 宿主独占配置协调、保存与目录提交。只在自己接受的修订上回滚，不覆盖外部改动。
 */
#include <plugin_runtime/host/workspace.hpp>
#include "package_compatibility.hpp"
#include "startup_result.hpp"
#include "session_commit_p.hpp"

namespace plugin_runtime::workbench {
namespace {
using extensions::Package;
using host::Action;
using loader::ParsedConfiguration;

/** @brief 只有与已审阅现场一致的配置和制品才能一起提交。 */
ErrorInfo conflict()
{
    return makeError(ErrorCode::ConfigConflict, "The workspace or installation changed before commit.");
}

/** @brief 读取逻辑别名，不将制品目录写入配置。 */
std::string aliasOf(const ParsedConfiguration& source, const std::string& plugin, const QString& moduleId)
{
    for (const auto& row : source.structure().entries())
        if (row.second.plugin == plugin) return row.second.module;
    return moduleId.toStdString();
}
} // namespace

bool HostWorkspace::canDeleteData(const Package& package) const
{
    if (!scheduler_->isCurrentThread() || !tracksDataRemoval() || !workspacePackage(package) ||
        !policy_.canDeleteLocalData || !policy_.deleteLocalData) return false;
    const auto live = resident_.find(package.moduleId);
    if (live != resident_.end() && !matchesRunningPackage(live->second.package, package)) return false;
    const auto allowed = policy_.canDeleteLocalData(package);
    return allowed.hasValue() && allowed.value();
}

/** @brief 一次操作只持有一组目标与事务，回执结算后由协调器释放。 */
class WorkspaceTransaction final {
public:
    /** @brief 原目标用于恢复，下载和文件定位只在活动操作的闭包内存活。 */
    WorkspaceTransaction(HostWorkspace& workspace, const WorkspaceChange& change,
                         std::shared_ptr<const loader::ValidatedCandidate> original,
                         std::shared_ptr<HostWorkspace::SuiteGuard> guard)
        : owner_(workspace), change_(change), original_(std::move(original)), guard_(std::move(guard)) {}

    /** @brief 仅在安全点后暂存归档或撤下定义；无工作区变更时同步提交。 */
    void begin(const host::OperationPreview& preview)
    {
        try {
            const auto& source = original_->source();
            const auto action = change_.action;
            intent_ = {change_.candidate ? change_.candidate->pluginId.toStdString() : preview.before.pluginId,
                       action == Action::Recreate};
            if (change_.candidate) {
                install(source, preview.request.mode);
                return;
            }
            const auto packages = checked(owner_.catalog_->installed());
            const auto item = std::find_if(packages.begin(), packages.end(), [&](const Package& package) {
                return package.moduleId == change_.moduleId;
            });
            if (item == packages.end()) {
                if (action != Action::Uninstall || !change_.installedHash.isEmpty() ||
                    change_.removal != Removal::References || !preview.before.unavailable) throw StartupError(conflict());
                const auto& id = preview.before.pluginId;
                accept(checked(loader::removeConfigurationEntries(source, id, aliasOf(source, id, change_.moduleId))));
                return;
            }
            if (item->packageHash != change_.installedHash) throw StartupError(conflict());
            if (action == Action::Uninstall) {
                remove(source, *item);
            } else if (item->kind == "language" && (action == Action::Enable || action == Action::Disable)) {
                checked(owner_.catalog_->selectLanguage(item->moduleId, item->packageHash, action == Action::Enable));
                done_.resolve();
            } else {
                if (!workspacePackage(*item)) throw StartupError(conflict());
                if (action == Action::Recreate || action == Action::Recover)
                    accept(source);
                else accept(configure(*item, source));
            }
        } catch (const StartupError& error) {
            fail(error.detail);
        }
    }

    /** @brief 先等协调，再等同修订保存，最后发布目录。回滚期间也等待真实任务结算。 */
    void poll()
    {
        if (done_.task().isReady()) return;
        try {
            if (!save_) {
                const auto result = accepted_->settled.tryResult();
                if (!result) return;
                if (!result->hasValue()) throw StartupError(result->error());
                const auto& report = result->value();
                if (report.outcome != loader::PlanOutcome::Applied &&
                    (report.outcome != loader::PlanOutcome::Pending || purge_))
                    throw StartupError(report.errors.empty() ? conflict() : report.errors.front());
                if (failure_ && !saved_) return finishFailure();
                save_.emplace(checked(owner_.save(accepted_->revision)));
            }
            const auto result = save_->tryResult();
            if (!result) return;
            if (!result->hasValue()) throw StartupError(result->error());
            const auto& saved = result->value();
            if (saved.revision != accepted_->revision ||
                (saved.outcome != loader::SaveOutcome::Written && saved.outcome != loader::SaveOutcome::Unchanged))
                throw StartupError(saved.error.value_or(conflict()));
            if (checked(owner_.snapshot()).coordinator.desiredRevision != accepted_->revision) throw StartupError(conflict());
            if (failure_) return finishFailure();
            saved_ = true;
            publish();
        } catch (const StartupError& error) {
            fail(error.detail);
        }
    }

    /** @brief 生命周期完成信号覆盖失败后的回滚。 */
    Task<void> settled() const { return done_.task(); }

private:
    /** @brief 经会话接受完整目标。重建意图不写入配置，也不短暂停用其他实例。 */
    void accept(const ParsedConfiguration& source)
    {
        save_.reset();
        const auto draft = checked(owner_.session_->preview(source.normalizedYaml()));
        accepted_.emplace(checked(loader::detail::SessionCommitAccess::apply(
            *owner_.session_, draft, intent_, owner_.current().value_or(OperationId{}))));
    }

    /** @brief 先登记同代工厂，再按显式意图编辑目标。重新安装保留原启用选择和实例配置。 */
    ParsedConfiguration configure(const Package& package, const ParsedConfiguration& source)
    {
        const auto id = package.pluginId.toStdString();
        auto location = owner_.module(id);
        const auto definition = location.hasValue() ? location.value() :
            checked(owner_.attach(package, aliasOf(source, id, package.moduleId)));
        if (!location.hasValue()) changed_.emplace_back(id, definition);
        std::optional<ParsedConfiguration> target(source);
        bool referenced = false;
        for (const auto& row : source.structure().entries()) {
            if (row.second.plugin != id) continue;
            referenced = true;
            const bool enable = change_.action == Action::Enable;
            if ((enable || change_.action == Action::Disable) && row.second.disabled == enable)
                target.emplace(checked(loader::setEntryEnabled(*target, row.first, enable)));
        }
        if (!referenced && change_.action != Action::Disable) {
            auto key = id;
            for (int n = 2; source.structure().entries().count(key); ++n) key = id + "-" + std::to_string(n);
            target.emplace(checked(loader::addConfigurationEntry(source, key, id,
                package.defaultConfig.isEmpty() ? "{}" : package.defaultConfig.toStdString(), {}, definition)));
        }
        return std::move(*target);
    }

    /** @brief 单包与联装共用目录锁和日志。逐一复核实际包；先准备提供者再装配消费方。 */
    void install(const ParsedConfiguration& source, host::ApplyMode mode)
    {
        staged_.emplace(checked(owner_.catalog_->prepareLinkedInstall(change_.packages)));
        const auto& packages = staged_->packages;
        if (packages.empty() || packages.first().packageHash != change_.candidate->packageHash ||
            packages.first().moduleId != change_.moduleId) throw StartupError(conflict());
        for (const auto& package : packages) {
            if (!supportsWorkbenchContract(package, owner_.policy_.contract) ||
                installationIdentity(owner_.bundled_, package.moduleId, package.pluginId) ||
                (packages.size() > 1 && !workspacePackage(package))) throw StartupError(conflict());
        }
        if (!workspacePackage(packages.first()) || (mode == host::ApplyMode::OnRestart && packages.size() == 1))
            return publish();
        std::optional<ParsedConfiguration> target(source);
        for (auto it = packages.crbegin(); it != packages.crend(); ++it) {
            const auto active = owner_.resident_.find(it->moduleId);
            if (active != owner_.resident_.end() && !matchesRunningPackage(active->second.package, *it)) continue;
            target.emplace(configure(*it, *target));
        }
        checked(staged_->bindWorkspace(target->normalizedYaml(), source.normalizedYaml()));
        accept(*target);
    }

    /** @brief 普通移除只撤销可用性，清理引用与删除数据需各自校验所有者。 */
    void remove(const ParsedConfiguration& source, const Package& package)
    {
        const auto id = package.pluginId.toStdString();
        const auto live = owner_.resident_.find(package.moduleId);
        const bool managed = workspacePackage(package) &&
            (live == owner_.resident_.end() || !live->second.package.packageHash.isEmpty());
        if (!managed && change_.removal != Removal::Keep) throw StartupError(conflict());
        if (package.kind == "desktop") {
            if (!owner_.policy_.releaseDesktop) throw StartupError(conflict());
            checked(owner_.policy_.releaseDesktop(package.moduleId));
        }
        if (!managed) return publish();
        if (change_.removal == Removal::Data) {
            if (!owner_.canDeleteData(package)) throw StartupError(conflict());
            purge_ = checked(owner_.planDataRemoval(package));
            deleting_ = package;
        }
        const auto location = owner_.module(id);
        const auto alias = aliasOf(source, id, package.moduleId);
        if (location.hasValue()) {
            if (location.value().alias != alias || live == owner_.resident_.end()) throw StartupError(conflict());
            checked(owner_.setAvailable(id, location.value(), false));
            changed_.emplace_back(id, location.value());
        }
        if (purge_ && purge_->currentAlias.empty()) return publish();
        if (change_.removal == Removal::Keep) accept(source);
        else accept(checked(loader::removeConfigurationEntries(source, id, alias)));
    }

    /** @brief 普通卸载从不获得数据清理回调，完全卸载只传递已核定的私有配置。 */
    void publish()
    {
        if (staged_) checked(staged_->commit());
        if (change_.action == Action::Uninstall && !change_.installedHash.isEmpty()) {
            std::function<Result<void>()> cleanup;
            if (guard_) cleanup = guard_->verify;
            if (purge_) cleanup = [this] {
                const auto offline = purge_->applyOffline();
                if (!offline.hasValue()) return offline;
                return owner_.policy_.deleteLocalData(*deleting_, purge_->configurations);
            };
            checked(owner_.catalog_->removeInstallation(change_.moduleId, change_.installedHash, cleanup));
        } else if (guard_) {
            checked(guard_->verify());
        } else if (change_.action == Action::Enable) {
            if (auto* ledger = dynamic_cast<extensions::InstallationOwnership*>(owner_.catalog_.get()))
                checked(ledger->takeOwnership(change_.moduleId, change_.installedHash));
        }
        if (guard_ && accepted_) guard_->revision = accepted_->revision;
        done_.resolve();
    }

    /** @brief 尚未提交时撤销可用性，再恢复原目标；修订变化或回滚失败时保留恢复材料。 */
    void fail(ErrorInfo error)
    {
        try {
            if (failure_) {
                if (staged_) staged_->retainForRecovery();
                failure_->causes.push_back(std::move(error));
                done_.reject(*failure_);
                return;
            }
            failure_.emplace(error);
            if (accepted_ && checked(owner_.snapshot()).coordinator.desiredRevision != accepted_->revision)
                throw StartupError(conflict());
            if (purge_) checked(purge_->restoreOffline());
            for (const auto& entry : changed_)
                checked(owner_.setAvailable(entry.first, entry.second, change_.action == Action::Uninstall));
            if (accepted_ && change_.action != Action::Recreate && change_.action != Action::Recover)
                accept(original_->source());
            else finishFailure();
        } catch (const StartupError& rollback) {
            if (staged_) staged_->retainForRecovery();
            error.causes.push_back(rollback.detail);
            done_.reject(std::move(error));
        }
    }

    /** @brief 原目标稳定后才放开目录锁；向调用者保留原始失败。 */
    void finishFailure()
    {
        if (staged_) {
            const auto aborted = staged_->abort();
            if (!aborted.hasValue()) failure_->causes.push_back(aborted.error());
        }
        done_.reject(*failure_);
    }

    HostWorkspace& owner_;
    const WorkspaceChange& change_;
    std::shared_ptr<const loader::ValidatedCandidate> original_;
    std::shared_ptr<HostWorkspace::SuiteGuard> guard_;
    loader::ReconcileIntent intent_;
    std::optional<extensions::PreparedInstall> staged_;
    std::optional<loader::AcceptedTarget> accepted_;
    std::optional<Task<loader::SaveReport>> save_;
    std::vector<std::pair<std::string, loader::PluginModule>> changed_;
    std::shared_ptr<WorkspacePurgeRegistry::Purge> purge_;
    std::optional<Package> deleting_;
    bool saved_ = false;
    std::optional<ErrorInfo> failure_;
    Promise<void> done_;
};

Result<host::Execution> HostWorkspace::start(const WorkspaceChange& change, const host::OperationPreview& preview,
                                             std::shared_ptr<SuiteGuard> guard)
{
    using Output = Result<host::Execution>;
    if (preview.request.mode == host::ApplyMode::WhenIdle)
        return policy_.replace(change.packages.front(), preview);
    const auto state = snapshot();
    if (!state.hasValue()) return Output::failure(state.error());
    const auto& coordinator = state.value().coordinator;
    if (!coordinator.desired || coordinator.desiredRevision != preview.before.revision)
        return Output::failure(conflict());
    auto transaction = std::make_shared<WorkspaceTransaction>(*this, change, coordinator.desired, std::move(guard));
    transaction->begin(preview);
    return Output::success({transaction->settled(), {}, [transaction] { transaction->poll(); }});
}
} // namespace plugin_runtime::workbench
