/** @file installed_update.cpp
 * @brief 受信单包的在位更新。目录暂存、模块切换、工作区保存和索引发布依次完成。
 */
#include "workbench.hpp"
#include "desktop_text.hpp"
#include "lifecycle.hpp"
#include "package_compatibility.hpp"
#include "qt_artifact_load_p.hpp"
#include "startup_result.hpp"
#include <plugin_runtime/host/workspace.hpp>
#include <plugin_runtime/replacement_operation.hpp>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDataStream>
#include <QFileInfo>
#include <QTimer>
#include <algorithm>

namespace plugin_runtime::workbench {
namespace {
using extensions::Package;
using extensions::ReviewedPackage;

/** @brief 仅接受普通、无配套、同源同身份、显式声明空闲换版的两代制品。 */
bool compatible(const Package& old, const Package& next, const ReviewedPackage& review)
{
    const auto contract = QStringLiteral(PLUGIN_RUNTIME_BUNDLE_CONTRACT);
    return old.moduleId == review.moduleId && next.moduleId == review.moduleId && next.pluginId == old.pluginId &&
           !old.packageHash.isEmpty() && review.installedHash && old.packageHash == *review.installedHash &&
           next.packageHash == review.archiveHash && old.sha256 != next.sha256 && old.updateSource == next.updateSource &&
           supportsWorkbenchContract(old, contract) && supportsWorkbenchContract(next, contract) &&
           (old.kind == "business" || old.kind == "service") && next.kind == old.kind &&
           old.lifecycle == "replaceWhenIdle" && next.lifecycle == old.lifecycle &&
           old.stateTransfer == next.stateTransfer && old.companions.empty() && next.companions.empty() &&
           !review.reuse && QVersionNumber::fromString(old.version) < QVersionNumber::fromString(next.version);
}

/** @brief 目录或工作区目标发生变化时要求重新审阅。 */
ErrorInfo conflict()
{
    return makeError(ErrorCode::ConfigConflict, "Installed package or workspace changed. Review the update again.");
}

/** @brief 固定审阅对象和影响范围。忙闲状态允许变化，影响实例和实际版本不允许变化。 */
QString fingerprint(const host::OperationPreview& preview)
{
    QByteArray bytes;
    QDataStream stream(&bytes, QIODevice::WriteOnly);
    stream.setVersion(QDataStream::Qt_5_15);
    const auto& target = preview.before;
    stream << QByteArray::fromStdString(preview.request.moduleId)
           << QByteArray::fromStdString(preview.request.candidateHash)
           << QByteArray::fromStdString(target.pluginId) << QByteArray::fromStdString(target.installedHash)
           << quint64(target.runtime.value()) << quint64(target.generation.value()) << quint64(target.revision);
    for (const auto& member : preview.affected) {
        stream << quint64(member.instance.value()) << quint64(member.runtime.value())
               << quint64(member.parent.value()) << quint64(member.epoch) << quint64(member.revision)
               << quint32(member.state);
    }
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

/** @brief 真实提交后同时更新运行登记和配置。未决持久化故障保留两代制品和恢复日志。 */
class InstalledUpdate final : public std::enable_shared_from_this<InstalledUpdate> {
public:
    /** @brief 管理器只交付已确认的归档信息，长操作由宿主的关闭屏障持有。 */
    InstalledUpdate(std::shared_ptr<Kernel> kernel, std::shared_ptr<qt::QtScheduler> scheduler,
                    std::shared_ptr<HostWorkspace> workspace, std::shared_ptr<extensions::Catalog> catalog,
                    ReviewedPackage review)
        : kernel_(std::move(kernel)), scheduler_(std::move(scheduler)), workspace_(std::move(workspace)),
          catalog_(std::move(catalog)), review_(std::move(review)),
          lifecycle_(kernel_, scheduler_, [this](const std::string& id) { return inspect(id); },
                     [this](const host::OperationPreview& preview) { return start(preview); })
    {
    }

    /** @brief 不持写锁等待空闲，计时器逐次推进，不嵌套处理 Qt 事件。 */
    Task<void> submit(const QString& expected)
    {
        try {
            const auto preview = checked(lifecycle_.preview({host::Action::Update, review_.moduleId.toStdString(),
                                                             review_.archiveHash.toStdString()}));
            if (expected.isEmpty() || fingerprint(preview) != expected) return failedTask(conflict());
            id_ = checked(lifecycle_.submit(preview));
            auto task = checked(lifecycle_.completion(id_));
            schedule();
            return task;
        } catch (const StartupError& error) {
            return failedTask(error.detail);
        }
    }

    /** @brief 校验前端审阅的候选摘要，预览期间不访问候选 DLL。 */
    Result<ui::ExtensionImpact> reviewScope() const
    {
        using Output = Result<ui::ExtensionImpact>;
        const auto preview = lifecycle_.preview({host::Action::Update, review_.moduleId.toStdString(),
                                                review_.archiveHash.toStdString()});
        if (!preview.hasValue()) return Output::failure(preview.error());
        const auto snapshot = kernel_->snapshot();
        if (!snapshot.hasValue()) return Output::failure(snapshot.error());
        const auto& names = snapshot.value().names;
        ui::ExtensionImpact impact{fingerprint(preview.value()), {}, preview.value().waiting};
        for (const auto& member : preview.value().affected) {
            const auto name = std::find_if(names.begin(), names.end(), [&](const auto& entry) {
                return entry.id == member.runtime;
            });
            const auto label = name == names.end() ? QString::number(member.runtime.value())
                                                   : QString::fromStdString(name->name);
            impact.instances.append(QStringLiteral("%1 · #%2").arg(label).arg(member.instance.value()));
        }
        return Output::success(std::move(impact));
    }

    /** @brief 已提交的内存切换必须等到保存和索引发布完成。 */
    Result<void> cancel() { return lifecycle_.cancel(id_); }

    /** @brief 只读取宿主进度，不调用即将被替换的插件。 */
    QString status() const
    {
        const auto current = lifecycle_.observe(id_);
        if (!current.hasValue()) return {};
        if (current.value().phase == host::Phase::Waiting)
            return startupText("startup.updateWaiting").arg(review_.moduleId);
        if (current.value().phase != host::Phase::Executing) return {};
        return (committed_ ? startupText("startup.updateSaving") : startupText("startup.updateApplying"))
            .arg(review_.moduleId);
    }

private:
    /** @brief 只读取宿主与内核已有的身份。持目录写锁后还要复核安装摘要。 */
    Result<host::PluginSnapshot> inspect(const std::string& id) const
    {
        using Output = Result<host::PluginSnapshot>;
        const auto resident = workspace_->resident(review_.moduleId);
        if (!resident || id != review_.moduleId.toStdString() || !review_.installedHash ||
            resident->package.packageHash != *review_.installedHash)
            return Output::failure(conflict());
        const auto state = workspace_->snapshot();
        if (!state.hasValue()) return Output::failure(state.error());
        const auto& coordinator = state.value().coordinator;
        const auto& store = state.value().store;
        if (!coordinator.desired || state.value().closing || coordinator.unsafe || store.external ||
            state.value().deliveryBlocked || coordinator.runningError)
            return Output::failure(conflict());
        host::PluginSnapshot result;
        result.moduleId = id;
        result.pluginId = resident->outputSource.pluginId;
        result.runtime = resident->outputSource.runtime;
        result.generation = resident->outputSource.generation;
        result.installedVersion = resident->package.version.toStdString();
        result.installedHash = resident->package.packageHash.toStdString();
        result.revision = coordinator.desiredRevision;
        result.installation = host::Installation::Installed;
        result.resources = host::ResourceState::Resident;
        result.busy = coordinator.activeRevision.has_value() || store.writing || store.queuedWrites != 0;
        bool enabled = false, disabled = false;
        for (const auto& row : coordinator.desired->source().structure().entries()) {
            if (row.second.plugin != result.pluginId) continue;
            if (row.second.effectiveDisabled) disabled = true;
            else enabled = true;
        }
        if (!enabled && !disabled) return Output::failure(conflict());
        result.enablement = enabled ? (disabled ? host::Enablement::Mixed : host::Enablement::Enabled)
                                    : host::Enablement::Disabled;
        const auto actual = kernel_->snapshot();
        if (!actual.hasValue()) return Output::failure(actual.error());
        for (const auto& instance : actual.value().instances) {
            if (instance.runtime != result.runtime) continue;
            result.instances.push_back(instance);
            if (instance.state == InstanceState::Active) result.runningVersion = resident->outputSource.moduleVersion;
        }
        return Output::success(std::move(result));
    }

    /** @brief 两代配置使用同一逻辑别名，在独立可信目录中各自复核真实文件。 */
    Result<host::Execution> start(const host::OperationPreview& preview)
    {
        using Output = Result<host::Execution>;
        try {
            const auto old = workspace_->resident(review_.moduleId);
            if (!old || preview.request.action != host::Action::Update ||
                preview.request.candidateHash != review_.archiveHash.toStdString() ||
                old->outputSource.runtime != preview.before.runtime)
                return Output::failure(conflict());
            const auto generations = checked(modules_->snapshot());
            const auto used = std::count_if(generations.begin(), generations.end(), [](const auto& item) {
                return item.state != module::ModuleState::Unloaded;
            });
            if (used >= module::ModuleManager::generationLimit)
                return Output::failure(makeError(ErrorCode::ModulePinned, "Resident limit reached. Restart required."));
            prepared_.emplace(checked(catalog_->prepareLinkedInstall({review_})));
            if (prepared_->packages.size() != 1 || !compatible(old->package, prepared_->packages.first(), review_))
                return Output::failure(conflict());
            const auto& next = prepared_->packages.first();
            const auto snapshot = checked(workspace_->snapshot());
            if (snapshot.coordinator.desiredRevision != preview.before.revision || !snapshot.coordinator.desired)
                return Output::failure(conflict());
            const auto& source = snapshot.coordinator.desired->source();
            checked(prepared_->bindWorkspace(source.normalizedYaml()));
            const auto root = QFileInfo(next.manifestPath).absolutePath().toStdString();
            const auto image = checked(module::detail::stageInstalledQtModule(root, next.moduleId.toStdString(),
                next.pluginId.toStdString(), next.version.toStdString(), next.sha256.toStdString(),
                old->outputSource.generation));
            auto factory = checked(module::qtRuntime(image.generation, {preview.before.pluginId, {}, {}}, scheduler_));
            if (old->definition.runtime.stateSchema().has_value() != old->package.stateTransfer ||
                factory.stateSchema().has_value() != next.stateTransfer)
                return Output::failure(makeError(ErrorCode::AbiMismatch, "State transfer declaration mismatch"));
            next_.emplace(old->definition);
            next_->runtime = factory;
            previous_ = old->outputSource.runtime;
            candidate_ = image.generation;
            const auto driver = workspace_->driver();
            const auto definitions = checked(driver->configurationDefinitions()->replacing({*next_}));
            auto target = std::make_shared<const loader::ValidatedCandidate>(checked(definitions->validate(source)));
            ReplacementRequest request;
            request.kernel = kernel_;
            request.scheduler = scheduler_;
            request.modules = modules_;
            request.previous = old->outputSource.generation;
            request.candidate = image.generation;
            request.pluginRoot = root;
            request.previousPluginRoot = QFileInfo(old->package.manifestPath).absolutePath().toStdString();
            request.confirmedMembers = preview.affected;
            request.definitions.push_back({previous_, factory});
            request.configurations.push_back({workspace_->session(), driver, definitions, target, preview.before.revision});
            replacement_.emplace(checked(ReplacementOperation::begin(std::move(request))));
            return Output::success({result_.task(), [this] {
                if (committed_) return Result<void>::failure(conflict());
                return replacement_->cancel();
            }});
        } catch (const StartupError& error) {
            return Output::failure(error.detail);
        }
    }

    /** @brief 运行事实先于持久选择。只有新工厂和实际来源都通过验证后才保存。 */
    void publishRuntime()
    {
        const auto& next = prepared_->packages.first();
        const auto origin = checked(modules_->runtimeOrigin(next_->runtime.id()));
        if (!origin || origin->generation != candidate_ || origin->moduleId != next.moduleId.toStdString() ||
            origin->pluginId != next.pluginId.toStdString())
            throw StartupError(conflict());
        checked(workspace_->publishReplacement(previous_, next, *next_,
            {origin->runtime, candidate_, origin->moduleId, next.version.toStdString(), origin->pluginId}));
        const auto state = checked(workspace_->snapshot());
        savedRevision_ = state.coordinator.desiredRevision;
        save_.emplace(checked(workspace_->save(savedRevision_)));
    }

    /** @brief 失败前未提交则撤销暂存。内存已经切换时只封存日志，不尝试重装退役镜像。 */
    void fail(ErrorInfo error)
    {
        if (prepared_) {
            if (committed_) prepared_->retainForRecovery();
            else {
                const auto aborted = prepared_->abort();
                if (!aborted.hasValue()) error.causes.push_back(aborted.error());
            }
        }
        result_.reject(std::move(error));
    }

    /** @brief 只结算一次。旧服务恢复成功也应向更新调用者报告候选失败。 */
    void settle()
    {
        if (!replacement_ || result_.task().isReady()) return;
        if (!committed_) {
            auto report = replacement_->settled().tryResult();
            if (!report) return;
            if (!report->hasValue()) return fail(report->error());
            const auto& value = report->value();
            committed_ = value.committed;
            if (!committed_) {
                const auto code = value.outcome == ReplacementOutcome::Cancelled ? ErrorCode::OperationCancelled
                    : value.recovered ? ErrorCode::ActivationFailed : ErrorCode::RecoveryFailed;
                auto error = makeError(code, "Candidate was not applied.");
                error.causes = value.errors;
                return fail(std::move(error));
            }
            publishRuntime();
        }
        const auto saved = save_->tryResult();
        if (!saved) return;
        if (!saved->hasValue()) return fail(saved->error());
        const auto& receipt = saved->value();
        if (receipt.revision != savedRevision_ || (receipt.outcome != loader::SaveOutcome::Written &&
            receipt.outcome != loader::SaveOutcome::Unchanged))
            return fail(receipt.error.value_or(conflict()));
        if (checked(workspace_->snapshot()).coordinator.desiredRevision != savedRevision_) return fail(conflict());
        checked(prepared_->commit());
        result_.resolve();
    }

    /** @brief 捕获宿主操作，不捕获管理器实例。工作台退出须先等待本操作结算。 */
    void schedule()
    {
        QTimer::singleShot(25, QCoreApplication::instance(), [self = shared_from_this()] {
            try {
                self->settle();
            } catch (const StartupError& error) {
                self->fail(error.detail);
            } catch (...) {
                self->fail(makeError(ErrorCode::CallbackFailed, "Installed package settlement failed"));
            }
            const auto advanced = self->lifecycle_.advance();
            if (!advanced.hasValue()) return;
            const auto state = self->lifecycle_.observe(self->id_);
            if (state.hasValue() && (state.value().phase == host::Phase::Waiting ||
                                     state.value().phase == host::Phase::Executing))
                self->schedule();
        });
    }

    std::shared_ptr<Kernel> kernel_;
    std::shared_ptr<qt::QtScheduler> scheduler_;
    std::shared_ptr<HostWorkspace> workspace_;
    std::shared_ptr<extensions::Catalog> catalog_;
    ReviewedPackage review_;
    std::shared_ptr<module::ModuleManager> modules_ = std::make_shared<module::ModuleManager>();
    host::LifecycleService lifecycle_;
    OperationId id_;
    RuntimeId previous_;
    GenerationId candidate_;
    std::optional<extensions::PreparedInstall> prepared_;
    std::optional<loader::ConfiguredPlugin> next_;
    std::optional<ReplacementOperation> replacement_;
    std::optional<Task<loader::SaveReport>> save_;
    std::uint64_t savedRevision_ = 0;
    bool committed_ = false;
    Promise<void> result_;
};
} // namespace

Result<ui::ExtensionImpact> Workbench::previewInstalled(const QString& moduleId, const QString& archiveHash)
{
    const auto allowed = checkRoleChange();
    if (!allowed.hasValue()) return Result<ui::ExtensionImpact>::failure(allowed.error());
    const auto live = workspace_->resident(moduleId);
    if (!live) return Result<ui::ExtensionImpact>::failure(conflict());
    ReviewedPackage review{{}, archiveHash, moduleId, live->package.packageHash, {}, {}, false};
    InstalledUpdate preview(kernel, scheduler, workspace_, catalog_, std::move(review));
    return preview.reviewScope();
}

Task<void> Workbench::replaceInstalled(const extensions::ReviewedPackage& review, const QString& expected)
{
    const auto allowed = checkRoleChange();
    if (!allowed.hasValue()) return failedTask(allowed.error());
    auto update = std::make_shared<InstalledUpdate>(kernel, scheduler, workspace_, catalog_, review);
    roleChange_ = update->submit(expected);
    const std::weak_ptr<InstalledUpdate> weak = update;
    cancelUpdate_ = [weak] {
        const auto current = weak.lock();
        return current && current->cancel().hasValue();
    };
    updateStatus_ = [weak] {
        const auto current = weak.lock();
        return current ? current->status() : QString{};
    };
    return *roleChange_;
}

QString Workbench::updateStatus() const
{
    return updateStatus_ ? updateStatus_() : QString{};
}

bool Workbench::cancelPendingUpdate()
{
    return cancelUpdate_ && cancelUpdate_();
}
} // namespace plugin_runtime::workbench
