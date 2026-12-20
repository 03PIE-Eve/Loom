/** @file workspace_suite.cpp
 * @brief 从真实安装回执和运行时依赖计算组合操作。审阅与每步准入共用同一现场核验。
 */
#include <plugin_runtime/host/workspace.hpp>
#include "package_compatibility.hpp"
#include "startup_result.hpp"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDataStream>
#include <QTimer>
#include <set>

namespace plugin_runtime::workbench {
namespace {
using namespace host;
using extensions::Package;
using extensions::InstallLedger;
using extensions::InstallationOwnership;
using Edges = std::map<QString, std::set<QString>>;

/** @brief 任何来源、依赖或配置变化均要求重新审阅，不重用旧确认。 */
ErrorInfo stale(const char* phase = "suite.review")
{
    auto error = makeError(ErrorCode::ConfigConflict, "The suite, dependencies or workspace changed. Review again.");
    error.phase = phase;
    return error;
}

/** @brief 消费者包含声明边、等待者及已实际提交的动态租约。子实例归入其所属模块。 */
struct Relations {
    Edges consumers;
    QMap<QString, QString> missing;
    std::map<InstanceId, QString> owners;
    std::map<RuntimeId, QString> modules;

    /** @brief 仅在关系跨模块时记录，无法归属的运行中消费者保守地作为外部使用者。 */
    void link(const QString& provider, const QString& consumer)
    {
        if (!provider.isEmpty() && provider != consumer)
            consumers[provider].insert(consumer.isEmpty() ? QStringLiteral("external") : consumer);
    }

    /** @brief 停用后从驻留契约恢复强依赖，不能用安装配套顺序代替服务提供方向。 */
    Relations(const std::map<QString, HostResident>& residents, const WorkspaceInventory& inventory,
              const KernelSnapshot& tree, const ServiceGraphSnapshot& graph)
    {
        std::map<ServiceKey, std::vector<std::pair<QString, const ServiceOutput*>>> outputs;
        for (const auto& [id, resident] : residents) {
            const auto& runtime = resident.definition.runtime;
            modules[runtime.id()] = id;
            if (!inventory.states.at(id).configured) continue;
            for (const auto& output : runtime.outputs()) outputs[output.key].emplace_back(id, &output);
        }
        for (const auto& instance : tree.instances) {
            const auto found = modules.find(instance.runtime);
            owners[instance.instance] = found == modules.end() ? owners[instance.parent] : found->second;
        }
        std::set<ServiceKey> published;
        for (const auto& edge : graph.bindings) {
            const auto& source = owners[edge.provider];
            if (edge.binding.state == BindingState::Published) published.insert(edge.binding.key);
            for (const auto& consumer : edge.consumers) link(source, owners[consumer.instance]);
        }
        for (const auto& [id, resident] : residents) {
            if (!inventory.states.at(id).configured) continue;
            for (const auto& input : resident.definition.runtime.requirements()) {
                const auto& candidates = outputs[input.key];
                if (candidates.empty() && published.count(input.key)) continue;
                bool compatible = false;
                for (const auto& [source, output] : candidates) {
                    link(source, id);
                    const auto& metadata = output->metadata;
                    const auto supports = [&](const auto& name) {
                        return std::find(metadata.capabilities.begin(), metadata.capabilities.end(), name) != metadata.capabilities.end();
                    };
                    compatible |= output->type == input.type && metadata.minor >= input.minimumMinor &&
                        std::all_of(input.capabilities.begin(), input.capabilities.end(), supports);
                }
                if (!compatible || candidates.size() > 1) missing[id] = QString::fromStdString(input.key.name);
            }
        }
    }
};

/** @brief 离线工作区可能只登记使用方。沿服务提供方向和强制配套传递保护，不能扩大卸载范围。 */
QSet<QString> sharedPackages(const WorkspacePurgeRegistry::Scope& scope, const QMap<QString, Package>& packages,
                             const Relations& graph)
{
    QMap<QString, QStringList> required;
    for (const auto& [provider, users] : graph.consumers)
        for (const auto& user : users) required[user].append(provider);
    QStringList pending;
    for (const auto& package : packages) {
        if (!scope.exclusive || scope.otherPlugins.contains(package.pluginId) || scope.otherModules.contains(package.moduleId))
            pending.append(package.moduleId);
        for (const auto& link : package.companions)
            if (!link.optional) required[package.moduleId].append(link.moduleId);
    }
    QSet<QString> retained;
    while (!pending.isEmpty()) {
        const auto id = pending.takeLast();
        if (retained.contains(id)) continue;
        retained.insert(id);
        pending.append(required.value(id));
    }
    return retained;
}

/** @brief 保留同一确认中已成功移除的入口依据，仅用于验证当前队列后续配套。 */
struct Receipt {
    Package package;
    extensions::InstallOrigin origin;
};

/** @brief 执行期间只保留实际使用的写入意图。临时范围锁在当前步骤结束后释放。 */
struct Assessment {
    SuiteReview review;
    QMap<QString, WorkspaceChange> changes;
    QMap<QString, Receipt> receipts;
    std::shared_ptr<WorkspacePurgeRegistry::Scope> scope;
    QString indexHash;
    ConfigRevision revision = 0;
};

/** @brief 对用户选中的关系子图排序。循环无安全执行顺序。 */
QStringList ordered(const Edges& edges, const QStringList& selected, bool enable)
{
    std::set<QString> pending(selected.cbegin(), selected.cend());
    QStringList order;
    while (!pending.empty()) {
        const auto next = std::find_if(pending.begin(), pending.end(), [&](const auto& id) {
            for (const auto& [provider, consumers] : edges)
                if (pending.count(provider) && consumers.count(id)) return false;
            return true;
        });
        if (next == pending.end()) return {};
        order.append(*next);
        pending.erase(next);
    }
    if (!enable) std::reverse(order.begin(), order.end());
    return order;
}

/** @brief 校验根包仍与本次选中的配套来源、版本范围及安装批次匹配。 */
bool validPair(const Package& root, const Package& target)
{
    return std::any_of(root.companions.begin(), root.companions.end(), [&](const auto& link) {
        return extensions::matchesCompanion(link, target);
    });
}

/** @brief 宿主依据安装证明保留独立来源、受保护角色以及不可靠的旧记录。 */
SuiteReason ownership(const SuiteRequest& request, SuiteMember& row, const QMap<QString, Package>& packages,
                      const InstallLedger& ledger, const QVector<Package>& bundled)
{
    const auto item = packages.constFind(row.moduleId);
    if (installationIdentity(bundled, row.moduleId) || (item != packages.cend() && !workspacePackage(*item)))
        return SuiteReason::Protected;
    if (item == packages.cend()) return SuiteReason::Conflict;
    row.version = item->version;
    const auto receipt = ledger.records.constFind(row.moduleId);
    if (receipt == ledger.records.cend() || receipt->packageHash != item->packageHash) return SuiteReason::Unknown;
    if (receipt->batch.isEmpty()) return SuiteReason::Independent;
    row.root = receipt->root;
    if (ledger.workspace.isEmpty() || receipt->workspace != ledger.workspace) return SuiteReason::OtherWorkspace;
    const auto root = packages.constFind(row.root);
    const auto source = ledger.records.value(row.root);
    if (!request.members.contains(row.root) || source.batch != receipt->batch || source.root != row.root ||
        source.workspace != ledger.workspace || root == packages.cend() || source.packageHash != root->packageHash)
        return SuiteReason::Independent;
    if (root->companions.empty() || (row.root != row.moduleId && !validPair(*root, *item))) return SuiteReason::Conflict;
    return SuiteReason::Ready;
}

/** @brief 避免将组内已确认并顺序处理的删除当作先前缺包。 */
bool compatible(const Package& root, const QMap<QString, Package>& packages)
{
    for (const auto& link : root.companions) {
        const auto target = packages.constFind(link.moduleId);
        if (target == packages.cend()) {
            if (!link.optional) return false;
        } else if (!extensions::matchesCompanion(link, *target)) return false;
    }
    return true;
}

/** @brief 固定选择、磁盘修订、实际使用者与各项生效范围。 */
QString seal(const SuiteRequest& request, const Assessment& plan, const Relations& graph,
             const WorkspaceInventory& inventory)
{
    QByteArray bytes;
    QDataStream data(&bytes, QIODevice::WriteOnly);
    data.setVersion(QDataStream::Qt_5_15);
    data << quint32(request.action) << request.members << request.selected << plan.indexHash << quint64(plan.revision)
         << plan.scope->versions << plan.scope->exclusive << plan.review.order;
    for (const auto& row : plan.review.members) {
        data << row.moduleId << row.version << row.root << row.related << quint32(row.reason) << quint32(row.action);
        const auto item = inventory.states.find(row.moduleId);
        if (item == inventory.states.end()) continue;
        const auto& state = item->second;
        data << QString::fromStdString(state.installedHash) << quint64(state.runtime.value()) << quint64(state.generation.value())
             << quint32(state.enablement) << quint64(state.configured);
        for (const auto& instance : state.instances)
            data << quint64(instance.instance.value()) << quint64(instance.epoch) << quint32(instance.state);
    }
    for (const auto& [id, users] : graph.consumers) {
        data << id << quint64(users.size());
        for (const auto& user : users) data << user;
    }
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}
} // namespace

/** @brief 执行器与生命周期任务同寿。桌面只能请求停止，不能修改实际队列。 */
class SuiteRun final : public std::enable_shared_from_this<SuiteRun> {
public:
    /** @brief 记录独立的确认输入，不从共享进度对象读取归属或完成状态。 */
    SuiteRun(std::weak_ptr<HostWorkspace> owner, SuiteRequest request, std::shared_ptr<SuiteProgress> progress)
        : owner_(std::move(owner)), request_(std::move(request)), progress_(std::move(progress)) {}

    /** @brief 预览、受理和实际开始前均从同一组真实来源计算。 */
    static Assessment assess(const HostWorkspace& host, const SuiteRequest& request, const QMap<QString, Receipt>& removed = {})
    {
        const auto action = request.action;
        const auto* ledger = dynamic_cast<const InstallationOwnership*>(host.catalog_.get());
        const std::set<QString> members(request.members.cbegin(), request.members.cend());
        if (!host.scheduler_->isCurrentThread() || !ledger || !host.tracksDataRemoval() || members.empty() ||
            (action != Action::Enable && action != Action::Disable && action != Action::Uninstall) ||
            members.size() != std::size_t(request.members.size()) || members.count(QString{}) ||
            std::set<QString>(request.selected.cbegin(), request.selected.cend()).size() != std::size_t(request.selected.size()))
            throw StartupError(stale());
        const auto snapshot = checked(host.snapshot());
        const auto& baseline = snapshot.store.baseline;
        if (!baseline || !snapshot.coordinator.desired || snapshot.coordinator.activeRevision ||
            snapshot.closing || snapshot.store.external || snapshot.store.writing) throw StartupError(stale());

        // 首次启动和回滚都会递增修订。无文件时只接受默认空目标，不能把用户未保存的配置当作基线。
        if (snapshot.store.dirty) {
            const auto disk = checked(loader::parseConfiguration(
                baseline->version.exists ? baseline->text : loader::emptyWorkspaceYaml));
            if (disk.normalizedYaml() != snapshot.coordinator.desired->source().normalizedYaml()) throw StartupError(stale());
        }

        Assessment plan;
        plan.scope = std::make_shared<WorkspacePurgeRegistry::Scope>(checked(host.protection_->inspect(baseline->version)));
        auto origins = checked(ledger->origins());
        plan.indexHash = origins.indexHash;
        plan.revision = snapshot.coordinator.desiredRevision;
        const auto inventory = checked(host.collect());
        QMap<QString, Package> packages;
        for (const auto& package : inventory.installed) packages.insert(package.moduleId, package);
        auto verified = packages;
        for (auto it = removed.cbegin(); it != removed.cend(); ++it) {
            if (packages.contains(it.key())) throw StartupError(stale());
            verified.insert(it.key(), it->package);
            origins.records.insert(it.key(), it->origin);
        }
        const auto tree = checked(host.kernel_->snapshot(KernelView::Tree));
        auto graph = Relations(host.resident_, inventory, tree, checked(host.kernel_->services().dependencyGraph()));
        const auto shared = action == Action::Uninstall ? sharedPackages(*plan.scope, packages, graph) : QSet<QString>{};
        auto& review = plan.review;
        for (const auto& id : request.members) {
            if (removed.contains(id)) continue;
            SuiteMember row{id, {}, {}, {}, SuiteReason::Unknown, action};
            row.reason = ownership(request, row, verified, origins, host.bundled_);
            if (row.reason == SuiteReason::Ready) {
                const auto& state = inventory.states.at(id);
                const auto& package = *packages.constFind(id);
                const auto& target = snapshot.coordinator.desired->source().structure().entries();
                const auto entry = std::find_if(target.begin(), target.end(), [&](const auto& item) {
                    return item.second.plugin == package.pluginId.toStdString();
                });
                const auto resident = host.resident_.find(id);
                if (entry == target.end() || state.configured != 1 || entry->second.module != id.toStdString() ||
                    entry->first.find('/') != std::string::npos ||
                    std::any_of(target.begin(), target.end(), [&](const auto& nested) {
                        return nested.first.find(entry->first + "/") == 0;
                    }) ||
                    entry->second.disabled != entry->second.effectiveDisabled || !entry->second.inject.empty() ||
                    !entry->second.realms.empty() || resident == host.resident_.end() ||
                    resident->second.package.packageHash != package.packageHash || state.missingFile || state.unavailable ||
                    state.blocked || state.update == UpdateState::RestartRequired ||
                    !supportsWorkbenchContract(package, host.policy_.contract) ||
                    !compatible(*verified.constFind(row.root), verified)) row.reason = SuiteReason::Conflict;
                else if (action == Action::Enable && graph.missing.contains(id)) {
                    row.related = graph.missing.value(id);
                    row.reason = SuiteReason::Dependency;
                } else if (shared.contains(id)) {
                    row.action = Action::Disable;
                    row.reason = SuiteReason::Shared;
                }
                if (row.selectable() && ((row.action == Action::Enable && state.enablement == Enablement::Enabled) ||
                    (row.action == Action::Disable && state.enablement == Enablement::Disabled)))
                    row.reason = SuiteReason::Already;
                if (row.selectable()) {
                    WorkspaceChange change{row.action, id, package.packageHash,
                        row.action == Action::Uninstall ? Removal::References : Removal::Keep};
                    const auto preview = host.plan(change);
                    if (!preview.hasValue() || preview.value().waiting) row.reason = SuiteReason::Busy;
                    else {
                        for (const auto& instance : preview.value().affected)
                            graph.link(id, graph.owners[instance.instance]);
                        plan.receipts.insert(id, {package, origins.records.value(id)});
                        plan.changes.insert(id, std::move(change));
                    }
                }
            }
            review.members.append(row);
        }
        // 卸载还须保护其他已安装入口的必需配套，包括没有运行实例的入口。
        for (auto& row : review.members) {
            if (!row.selectable()) continue;
            const auto& id = row.moduleId;
            const auto reject = [&](SuiteReason reason, const QString& related) {
                row.reason = reason;
                row.related = related;
                plan.changes.remove(id);
            };
            const auto included = [&](const QString& module) {
                return plan.changes.contains(module) && (request.selected.contains(module) || !request.selected.contains(id));
            };
            if (row.action == Action::Uninstall) {
                for (const auto& candidate : packages) {
                    if (candidate.moduleId == row.root && included(row.root) &&
                        plan.changes.value(row.root).action == Action::Uninstall) continue;
                    for (const auto& link : candidate.companions)
                        if (link.moduleId == id && !link.optional) reject(SuiteReason::InUse, candidate.moduleId);
                }
            }
            if (row.action == Action::Enable) {
                for (const auto& [provider, consumers] : graph.consumers) {
                    if (consumers.count(id) && !included(provider) &&
                        inventory.states.at(provider).running != Running::Active)
                        reject(SuiteReason::Dependency, provider);
                }
            } else {
                for (const auto& user : graph.consumers[id]) {
                    const auto state = inventory.states.find(user);
                    const auto active = state == inventory.states.end() || state->second.enablement != Enablement::Disabled ||
                                        !state->second.instances.empty();
                    if (row.action == Action::Uninstall && (!included(user) ||
                        plan.changes.value(user).action != Action::Uninstall))
                        reject(SuiteReason::InUse, user);
                    else if (active && !included(user)) reject(SuiteReason::InUse, user);
                }
            }
        }
        if (request.selected.isEmpty()) return plan;
        for (const auto& id : request.selected)
            if (!plan.changes.contains(id)) return plan;
        review.order = ordered(graph.consumers, request.selected, action == Action::Enable);
        if (review.order.isEmpty()) {
            for (auto& row : review.members)
                if (request.selected.contains(row.moduleId)) row.reason = SuiteReason::Conflict;
        } else review.fingerprint = seal(request, plan, graph, inventory);
        return plan;
    }

    /** @brief 一次确认只启动一次执行，后续步骤仍需符合本次顺序、范围和生效方式。 */
    Task<void> begin(const QString& fingerprint)
    {
        const auto host = owner_.lock();
        if (!host || !progress_ || fingerprint.isEmpty() || progress_->stop || host->current() || !host->suite_.expired())
            throw StartupError(stale());
        auto approval = assess(*host, request_);
        if (approval.review.fingerprint != fingerprint) throw StartupError(stale("suite.approval"));
        host->suite_ = shared_from_this();
        *progress_ = {};
        order_ = approval.review.order;
        actions_ = approval.changes;
        approved_ = approval.receipts;
        index_ = approval.indexHash;
        external_ = approval.scope->versions;
        exclusive_ = approval.scope->exclusive;
        submit(*host, approval);
        return done_.task();
    }

private:
    /** @brief 进入单项生命周期后再次核对作用域，保持门锁直到提交或回退完成。 */
    Result<Execution> start(HostWorkspace& host, const OperationPreview& preview, const QString& expected)
    {
        try {
            if (progress_->stop) return Result<Execution>::failure(cancelled());
            auto fresh = assess(host, request_, removed_);
            if (fresh.review.fingerprint != expected) return Result<Execution>::failure(stale("suite.start"));
            guard_->verify = [weak = owner_, scope = fresh.scope, index = fresh.indexHash] {
                const auto current = weak.lock();
                if (!current) return Result<void>::failure(stale());
                const auto state = current->snapshot();
                if (!state.hasValue() || !state.value().store.baseline) return Result<void>::failure(stale());
                const auto ledger = dynamic_cast<const InstallationOwnership&>(*current->catalog_).origins();
                if (!ledger.hasValue() || ledger.value().indexHash != index) return Result<void>::failure(stale("suite.ledger"));
                return scope->verify(state.value().store.baseline->version);
            };
            return host.start(actions_[order_.first()], preview, guard_);
        } catch (const StartupError& error) {
            return Result<Execution>::failure(error.detail);
        }
    }

    /** @brief 按核准顺序仅提交首项，提交时冻结所用意图，不再访问桌面可写的字段。 */
    void submit(HostWorkspace& host, const Assessment& fresh)
    {
        if (fresh.review.fingerprint.isEmpty() || order_.isEmpty() ||
            fresh.review.order.first() != order_.first() || fresh.indexHash != index_ || fresh.scope->versions != external_ ||
            fresh.scope->exclusive != exclusive_) throw StartupError(stale("suite.scope"));
        for (const auto& id : order_) {
            const auto row = fresh.changes.constFind(id);
            if (row == fresh.changes.cend() || row->installedHash != actions_[id].installedHash ||
                row->action != actions_[id].action) throw StartupError(stale("suite.action"));
        }
        const auto& first = order_.first();
        const auto preview = checked(host.plan(actions_[first]));
        guard_ = std::make_shared<HostWorkspace::SuiteGuard>();
        auto self = shared_from_this();
        const auto id = checked(host.lifecycle_.submit(preview,
            [self, expected = fresh.review.fingerprint](const OperationPreview& step) {
                const auto owner = self->owner_.lock();
                if (!owner) return Result<Execution>::failure(stale());
                return self->start(*owner, step, expected);
            }));
        progress_->current = first;
        checked(host.completion(id)).thenOn(host.scheduler_, [self](const Result<void>& result) { self->settle(result); });
        host.schedule(id);
    }

    /** @brief 停止只影响未执行项，当前步骤必须先交付真实结果。 */
    static ErrorInfo cancelled()
    {
        return makeError(ErrorCode::OperationCancelled, "Stopped before the next suite operation.");
    }

    /** @brief 保存后读回已启用、已停用或已移除的精确状态，不能以任务完成代替生效。 */
    void settle(const Result<void>& result)
    {
        guard_->verify = {};
        try {
            if (!result.hasValue()) throw StartupError(result.error());
            const auto host = owner_.lock();
            if (!host) throw StartupError(stale());
            const auto id = order_.first();
            const auto action = actions_[id].action;
            const auto actual = checked(host->inspect(id));
            if (actual.revision != guard_->revision ||
                (action == Action::Uninstall && (actual.installation != Installation::Absent || actual.configured != 0)) ||
                (action == Action::Disable && actual.enablement != Enablement::Disabled) ||
                (action == Action::Enable && (actual.enablement != Enablement::Enabled || actual.running != Running::Active)) ||
                (action != Action::Enable && !actual.instances.empty())) throw StartupError(stale("suite.readback"));
            progress_->completed.append(id);
            progress_->current.clear();
            if (action == Action::Uninstall) {
                removed_.insert(id, approved_.value(id));
                index_ = checked(dynamic_cast<const InstallationOwnership&>(*host->catalog_).origins()).indexHash;
            }
            order_.removeFirst();
            request_.selected.removeAll(id);
            if (order_.isEmpty()) {
                done_.resolve();
                return;
            }
            // 每步之间让出事件循环，允许停止、关闭和文件夹调整中断后续操作。
            QTimer::singleShot(0, QCoreApplication::instance(), [self = shared_from_this()] { self->resume(); });
        } catch (const StartupError& error) {
            done_.reject(error.detail);
        }
    }

    /** @brief 禁止跨越其他配置修订或新出现的消费者继续执行。 */
    void resume()
    {
        try {
            if (progress_->stop) throw StartupError(cancelled());
            const auto host = owner_.lock();
            if (!host) throw StartupError(stale());
            const auto fresh = assess(*host, request_, removed_);
            if (fresh.revision != guard_->revision) throw StartupError(stale("suite.revision"));
            submit(*host, fresh);
        } catch (const StartupError& error) {
            done_.reject(error.detail);
        }
    }

    std::weak_ptr<HostWorkspace> owner_;
    SuiteRequest request_;
    std::shared_ptr<SuiteProgress> progress_;
    std::shared_ptr<HostWorkspace::SuiteGuard> guard_;
    QStringList order_;
    QString index_;
    QMap<QString, Receipt> approved_, removed_;
    QMap<QString, WorkspaceChange> actions_;
    QMap<QString, QString> external_;
    bool exclusive_ = false;
    Promise<void> done_;
};

Result<SuiteReview> HostWorkspace::reviewSuite(const SuiteRequest& request) const
{
    try {
        if (current() || !suite_.expired()) throw StartupError(stale());
        return Result<SuiteReview>::success(SuiteRun::assess(*this, request).review);
    } catch (const StartupError& error) {
        return Result<SuiteReview>::failure(error.detail);
    }
}

Task<void> HostWorkspace::applySuite(SuiteRequest request, QString fingerprint, std::shared_ptr<SuiteProgress> progress)
{
    try {
        return std::make_shared<SuiteRun>(weak_from_this(), std::move(request), std::move(progress))->begin(fingerprint);
    } catch (const StartupError& error) {
        return failedTask(error.detail);
    }
}
} // namespace plugin_runtime::workbench
