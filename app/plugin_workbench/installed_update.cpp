/** @file installed_update.cpp
 * @brief 受信单包的在位更新。目录暂存、模块切换、工作区保存和索引发布依次完成。
 */
#include "workbench.hpp"
#include "desktop_text.hpp"
#include "lifecycle.hpp"
#include "diagnostics.hpp"
#include "package_compatibility.hpp"
#include "qt_artifact_load_p.hpp"
#include "startup_result.hpp"
#include <plugin_runtime/host/workspace.hpp>
#include <plugin_runtime/replacement_operation.hpp>
#include <plugin_runtime/extensions/qt_module.hpp>
#include <QFileInfo>
#include <algorithm>

namespace plugin_runtime::workbench {
namespace {
using extensions::Package;
using extensions::ReviewedPackage;

/** @brief 仅接受普通、无配套、同源同身份、显式声明空闲换版的两代制品。 */
bool compatible(const Package& old, const Package& next, const ReviewedPackage& review)
{
    const auto contract = QStringLiteral(PLUGIN_RUNTIME_BUNDLE_CONTRACT);
    return !review.reuse && old.moduleId == review.moduleId && review.installedHash &&
           old.packageHash == *review.installedHash && next.packageHash == review.archiveHash &&
           installedUpdateMode(old, next, contract) == InstalledUpdateMode::WhenIdle;
}

/** @brief 目录或工作区目标发生变化时要求重新审阅。 */
ErrorInfo conflict()
{
    return makeError(ErrorCode::ConfigConflict, "Installed package or workspace changed. Review the update again.");
}

/** @brief 真实提交后同时更新运行登记和配置。未决持久化故障保留两代制品和恢复日志。 */
class InstalledUpdate final : public std::enable_shared_from_this<InstalledUpdate> {
public:
    /** @brief 管理器只交付已确认的归档信息，长操作由宿主的关闭屏障持有。 */
    InstalledUpdate(std::shared_ptr<Kernel> kernel, std::shared_ptr<qt::QtScheduler> scheduler,
                    HostWorkspace& workspace, std::shared_ptr<extensions::Catalog> catalog,
                    ReviewedPackage review, std::weak_ptr<host::RuntimeDiagnostics> diagnostics)
        : kernel_(std::move(kernel)), scheduler_(std::move(scheduler)), workspace_(workspace),
          catalog_(std::move(catalog)), review_(std::move(review)), diagnostics_(std::move(diagnostics))
    {
    }

    /** @brief 两代配置使用同一逻辑别名，在独立可信目录中各自复核真实文件。 */
    Result<host::Execution> start(const host::OperationPreview& preview)
    {
        using Output = Result<host::Execution>;
        try {
            const auto old = workspace_.resident(review_.moduleId);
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
            const auto snapshot = checked(workspace_.snapshot());
            if (snapshot.coordinator.desiredRevision != preview.before.revision || !snapshot.coordinator.desired)
                return Output::failure(conflict());
            const auto& source = snapshot.coordinator.desired->source();
            checked(prepared_->bindWorkspace(source.normalizedYaml(), {}));
            const auto root = QFileInfo(next.manifestPath).absolutePath().toStdString();
            const auto image = checked(module::detail::stageInstalledQtModule(root, next.moduleId.toStdString(),
                next.pluginId.toStdString(), next.version.toStdString(), next.sha256.toStdString(),
                old->outputSource.generation));
            auto factory = checked(module::qtRuntime(image.generation, module::QtPlugin::declared(preview.before.pluginId), scheduler_));
            if (old->definition.runtime.stateSchema().has_value() != old->package.stateTransfer ||
                factory.stateSchema().has_value() != next.stateTransfer)
                return Output::failure(makeError(ErrorCode::AbiMismatch, "State transfer declaration mismatch"));
            next_.emplace(old->definition);
            next_->runtime = factory;
            previous_ = old->outputSource.runtime;
            candidate_ = image.generation;
            const auto driver = workspace_.driver();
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
            request.configurations.push_back({workspace_.session(), driver, definitions, target, preview.before.revision});
            replacement_.emplace(checked(ReplacementOperation::begin(std::move(request))));
            const auto self = shared_from_this();
            return Output::success({result_.task(), [self] {
                if (self->committed_) return Result<void>::failure(conflict());
                return self->replacement_->cancel();
            }, [self] {
                try { self->settle(); }
                catch (const StartupError& error) { self->fail(error.detail); }
                catch (...) { self->fail(makeError(ErrorCode::CallbackFailed, "Installed package settlement failed")); }
            }});
        } catch (const StartupError& error) {
            return Output::failure(error.detail);
        }
    }

private:
    /** @brief 运行事实先于持久选择。只有新工厂和实际来源都通过验证后才保存。 */
    void publishRuntime(OperationId replacement)
    {
        const auto& next = prepared_->packages.first();
        const auto origin = checked(modules_->runtimeOrigin(next_->runtime.id()));
        if (!origin || origin->generation != candidate_ || origin->moduleId != next.moduleId.toStdString() ||
            origin->pluginId != next.pluginId.toStdString())
            throw StartupError(conflict());
        checked(workspace_.publishReplacement(previous_, next, *next_,
            {origin->runtime, candidate_, origin->moduleId, next.version.toStdString(), origin->pluginId}));
        const auto state = checked(workspace_.snapshot());
        savedRevision_ = state.coordinator.desiredRevision;
        if (const auto diagnostics = diagnostics_.lock())
            diagnostics->receipt(host::DiagnosticAction::Configuration, workspace_.current().value_or(OperationId{}),
                                 replacement, savedRevision_);
        save_.emplace(checked(workspace_.save(savedRevision_)));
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

    /** @brief 按换版回执的实际映射报告候选结果和恢复实例。两种结果共享同一换版与安装操作号。 */
    void reportReplacement(const ReplacementReport& report, std::optional<ErrorCode> error) const
    {
        const auto diagnostics = diagnostics_.lock();
        if (!diagnostics) return;
        const auto related = workspace_.current().value_or(OperationId{});
        if (report.instances.empty()) {
            const auto instance = report.errors.empty() ? InstanceId{}
                : report.errors.front().instance.value_or(InstanceId{});
            diagnostics->receipt(host::DiagnosticAction::Replacement, report.operation, related, 0, error, instance);
        }
        for (const auto& mapping : report.instances) {
            diagnostics->receipt(host::DiagnosticAction::Replacement, report.operation, related, 0, error,
                                 report.committed ? mapping.current : mapping.previous);
            if (report.recovered)
                diagnostics->receipt(host::DiagnosticAction::Recovery, report.operation, related, 0, {}, mapping.current);
        }
    }

    /** @brief 只结算一次。旧服务恢复成功也应向更新调用者报告候选失败。 */
    void settle()
    {
        if (!replacement_ || result_.task().isReady()) return;
        if (!committed_) {
            auto report = replacement_->settled().tryResult();
            if (!report) return;
            if (!report->hasValue()) {
                const auto& error = report->error();
                if (const auto diagnostics = diagnostics_.lock())
                    diagnostics->receipt(host::DiagnosticAction::Replacement, error.operation,
                        workspace_.current().value_or(OperationId{}), 0, error.code, error.instance.value_or(InstanceId{}));
                return fail(error);
            }
            const auto& value = report->value();
            committed_ = value.committed;
            if (!committed_) {
                const auto code = value.outcome == ReplacementOutcome::Cancelled ? ErrorCode::OperationCancelled
                    : value.recovered ? ErrorCode::ActivationFailed : ErrorCode::RecoveryFailed;
                reportReplacement(value, code);
                auto error = makeError(code, "Candidate was not applied.");
                error.operation = value.operation;
                error.causes = value.errors;
                return fail(std::move(error));
            }
            reportReplacement(value, {});
            publishRuntime(value.operation);
        }
        const auto saved = save_->tryResult();
        if (!saved) return;
        if (!saved->hasValue()) return fail(saved->error());
        const auto& receipt = saved->value();
        if (receipt.revision != savedRevision_ || (receipt.outcome != loader::SaveOutcome::Written &&
            receipt.outcome != loader::SaveOutcome::Unchanged))
            return fail(receipt.error.value_or(conflict()));
        if (checked(workspace_.snapshot()).coordinator.desiredRevision != savedRevision_) return fail(conflict());
        checked(prepared_->commit());
        result_.resolve();
    }

    std::shared_ptr<Kernel> kernel_;
    std::shared_ptr<qt::QtScheduler> scheduler_;
    HostWorkspace& workspace_;
    std::shared_ptr<extensions::Catalog> catalog_;
    ReviewedPackage review_;
    std::weak_ptr<host::RuntimeDiagnostics> diagnostics_;
    std::shared_ptr<module::ModuleManager> modules_ = std::make_shared<module::ModuleManager>();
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

WorkspacePolicy Workbench::workspacePolicy()
{
    WorkspacePolicy policy;
    policy.diagnostics = diagnostics_;
    policy.admit = [this] { return checkRoleChange(); };
    policy.replace = [this](const ReviewedPackage& review, const host::OperationPreview& preview) {
        return std::make_shared<InstalledUpdate>(kernel, scheduler, *workspace_, catalog_, review, diagnostics_)->start(preview);
    };
    policy.releaseDesktop = [this](const QString& id) {
        if (selection_.selected() == id) return Result<void>::failure(conflict());
        const auto requested = selection_.requested();
        if (!requested.hasValue()) return Result<void>::failure(requested.error());
        return requested.value() == id ? selection_.request(profile_->plugin(ProductRole::Desktop).moduleId)
                                       : Result<void>::success();
    };
    policy.canDeleteLocalData = [this](const extensions::Package& package) -> Result<bool> {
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
    policy.deleteLocalData = [this](const extensions::Package& package, const QStringList& configurations) {
        if (closing() || !supportsWorkbenchContract(package, QStringLiteral(PLUGIN_RUNTIME_BUNDLE_CONTRACT)) ||
            package.packageHash.isEmpty() || profile_->reserves(package.moduleId, package.pluginId))
            return Result<void>::failure(makeError(ErrorCode::InvalidArgument, "Data uninstall requires an installed workspace package."));
        const auto loaded = extensions::loadQtExtension(package.manifestPath, package.moduleId, package.pluginId, package.sha256);
        if (!loaded.hasValue()) return Result<void>::failure(loaded.error());
        return module::deleteQtPluginLocalData(loaded.value().generation, package.pluginId, configurations);
    };
    return policy;
}

WorkspaceAccess* Workbench::lifecycle() const
{
    return workspace_.get();
}

std::optional<host::OperationSnapshot> Workbench::activeOperation() const
{
    if (!workspace_) return {};
    const auto id = workspace_->current();
    if (!id) return {};
    return checked(workspace_->observe(*id));
}
} // namespace plugin_runtime::workbench
