/** @file kernel.cpp
 * @brief 实现插件登记、实例归属和全量停止结果汇总。
 */
#include "instance_ownership_p.hpp"
#include "kernel_p.hpp"
#include "replacement_scope_p.hpp"
#include "service_p.hpp"
#include <algorithm>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace plugin_runtime {
/** @brief 校验开放调度器与 owner 线程。 */
detail::KernelControl::KernelControl(std::shared_ptr<IScheduler> scheduler, KernelLimits limits)
    : limits_(limits), scheduler_(std::move(scheduler))
{
    if (!scheduler_ || !scheduler_->isOpen() || !scheduler_->isCurrentThread())
        throw std::invalid_argument("Kernel requires open owner-thread scheduler");
    if (!limits_.maximumInstances || !limits_.maximumInstancesPerRuntime || !limits_.maximumDepth)
        throw std::invalid_argument("Kernel limits must be positive");
    services_ = std::make_shared<ServiceRegistry>(scheduler_);
}

Result<void> detail::RuntimeUsage::check(const KernelLimits& limits, std::size_t total, std::size_t depth) const
{
    if (fault.valid()) {
        auto error = makeError(ErrorCode::InstanceQuarantined, "workload has an unconfirmed instance");
        error.instance = fault;
        return Result<void>::failure(std::move(error));
    }
    if (depth > limits.maximumDepth)
        return Result<void>::failure(makeError(ErrorCode::ResourceExhausted, "instance depth limit reached"));
    if (count >= limits.maximumInstancesPerRuntime)
        return Result<void>::failure(makeError(ErrorCode::ResourceExhausted, "runtime instance limit reached"));
    if (total >= limits.maximumInstances)
        return Result<void>::failure(makeError(ErrorCode::ResourceExhausted, "kernel instance limit reached"));
    return Result<void>::success();
}

/** @brief 在调用插件前完成名称登记；注册本身不执行激活。 */
Result<Runtime> detail::KernelControl::registerPlugin(std::string name, Runtime::Activate activate,
                                                      std::vector<ServiceRequirement> dependencies,
                                                      std::vector<ServiceOutput> outputs)
{
    if (!scheduler_->isCurrentThread()) return Result<Runtime>::failure(makeError(ErrorCode::WrongThread, "register requires owner thread"));
    if (closing_) return Result<Runtime>::failure(makeError(ErrorCode::ContextClosing, "kernel closing"));
    if (!scheduler_->isOpen()) return Result<Runtime>::failure(makeError(ErrorCode::SchedulerClosed, "scheduler closed"));
    if (name.empty() || !activate || runtimes_.find(name) != runtimes_.end())
        return Result<Runtime>::failure(makeError(ErrorCode::InvalidArgument, "invalid or duplicate plugin"));
    try {
        Runtime runtime(std::move(activate), std::move(dependencies), std::move(outputs));
        runtimes_.emplace(std::move(name), runtime);
        return Result<Runtime>::success(std::move(runtime));
    } catch (const std::invalid_argument& error) { return Result<Runtime>::failure(makeError(ErrorCode::InvalidArgument, error.what())); }
}

Result<Runtime> detail::KernelControl::registerRuntime(std::string name, const Runtime& runtime)
{
    if (!scheduler_->isCurrentThread())
        return Result<Runtime>::failure(makeError(ErrorCode::WrongThread, "register requires owner thread"));
    if (closing_)
        return Result<Runtime>::failure(makeError(ErrorCode::ContextClosing, "kernel closing"));
    if (!scheduler_->isOpen())
        return Result<Runtime>::failure(makeError(ErrorCode::SchedulerClosed, "scheduler closed"));
    if (name.empty() || !runtime.id().valid() || runtimes_.count(name))
        return Result<Runtime>::failure(makeError(ErrorCode::InvalidArgument, "invalid or duplicate runtime"));
    for (const auto& entry : runtimes_)
        if (entry.second.id() == runtime.id())
            return Result<Runtime>::failure(makeError(ErrorCode::InvalidArgument, "runtime already registered"));
    if (const auto at = services_->control_->replacementRuntimes.find(runtime.id());
        at != services_->control_->replacementRuntimes.end()) {
        auto error = makeError(ErrorCode::ConfigConflict, "runtime is owned by a replacement");
        error.operation = at->second;
        return Result<Runtime>::failure(std::move(error));
    }
    runtimes_.emplace(std::move(name), runtime);
    return Result<Runtime>::success(runtime);
}

Result<Instance> detail::InstanceOwnershipAccess::mount(Kernel& kernel,
                                                        std::shared_ptr<const InstanceOwnerIdentity> owner,
                                                        const Runtime& runtime, std::string config, RealmMap realms,
                                                        std::vector<ServiceRequirement> requirements)
{
    if (!owner || owner->thread != std::this_thread::get_id())
        return Result<Instance>::failure(makeError(ErrorCode::WrongThread, "owned mount requires owner thread"));
    const auto control = kernel.control_;
    return control->mountRoot({runtime, std::move(config), std::move(realms), std::move(requirements), {},
                               std::move(owner)});
}
Result<PublicationGroup> detail::KernelControl::holdPublication() const
{
    if (!scheduler_->isCurrentThread())
        return Result<PublicationGroup>::failure(
            makeError(ErrorCode::WrongThread, "publication requires owner thread"));
    if (closing_)
        return Result<PublicationGroup>::failure(makeError(ErrorCode::ContextClosing, "kernel closing"));
    return services_->holdPublication();
}

Result<void> detail::InstanceOwnershipAccess::checkDefinition(const Kernel& kernel, const Runtime& runtime,
                                                              const RealmMap& realms,
                                                              const std::vector<ServiceRequirement>& requirements)
{
    const auto control = kernel.control_;
    return control->checkMount(*control->services_, runtime, realms, requirements, std::nullopt);
}

/** @brief 预检与执行共用门禁。拒绝发生在登记实例与取得候选输出占用之前。 */
Result<void> detail::KernelControl::checkMount(const ServiceRegistry& registry, const Runtime& runtime,
                                               const RealmMap& realms, const std::vector<ServiceRequirement>& requirements,
                                               std::optional<WorkloadId> workload) const
{
    if (!scheduler_->isCurrentThread())
        return Result<void>::failure(makeError(ErrorCode::WrongThread, "mount requires owner thread"));
    if (closing_)
        return Result<void>::failure(makeError(ErrorCode::ContextClosing, "kernel closing"));
    if (!scheduler_->isOpen())
        return Result<void>::failure(makeError(ErrorCode::SchedulerClosed, "scheduler closed"));
    const bool registered = std::any_of(runtimes_.begin(), runtimes_.end(),
                                        [&](const auto& entry) { return entry.second.id() == runtime.id(); });
    if (!registered && !replacementOwnsDefinition(registry.publication_, runtime.id()))
        return Result<void>::failure(makeError(ErrorCode::InvalidArgument, "runtime not registered here"));
    if (workload) {
        auto allowed = admit(runtime.id(), *workload);
        if (!allowed.hasValue())
            return allowed;
    }
    return registry.replacementMountAccess(runtime, realms, requirements, true);
}

/** @brief 普通、托管、重挂和发布组的根实例在激活前完成实际登记。 */
Result<Instance> detail::KernelControl::mountRoot(MountInput input, const PublicationGroup* group)
{
    auto services = services_;
    if (group) {
        auto view = services->publicationView(*group);
        if (!view.hasValue())
            return Result<Instance>::failure(view.error());
        services = std::make_shared<ServiceRegistry>(std::move(view).value());
    }
    auto allowed = checkMount(*services, input.runtime, input.realms, input.requirements, input.workload);
    if (!allowed.hasValue())
        return Result<Instance>::failure(allowed.error());
    try {
        auto instance = Instance::prepareMount(std::move(input), scheduler_, std::move(services));
        registerRoot(instance);
        instance.startMount();
        return Result<Instance>::success(std::move(instance));
    } catch (const std::invalid_argument& error) {
        return Result<Instance>::failure(makeError(ErrorCode::InvalidArgument, error.what()));
    }
}

void detail::KernelControl::retireRoot(InstanceId instance)
{
    instances_.erase(instance);
}

/** @brief 先向所有实例广播停止，再在队列内汇总，不捕获 Kernel 裸指针。 */
Task<CleanupReport> detail::KernelControl::close()
{
    if (!scheduler_->isCurrentThread()) {
        Promise<CleanupReport> failed;
        failed.reject(makeError(ErrorCode::WrongThread, "close requires owner thread"));
        return failed.task();
    }
    if (closing_) return closed_.task();
    closing_ = true;
    const auto instances = members(KernelView::Roots);
    detail::shutdownReplacementScopes(services_->control_, false);
    /** @brief 独立于 Kernel 句柄生命周期的关闭汇总账目。 */
    struct Closing {
        std::size_t pending;
        CleanupReport report{true, {}};
        Promise<CleanupReport> promise;
        std::shared_ptr<ServiceRegistryControl> registry;
    };
    auto closing = std::make_shared<Closing>(Closing{instances.size(), {true, {}}, closed_, services_->control_});
    if (instances.empty()) {
        detail::shutdownReplacementScopes(services_->control_, true, {true, {}});
        closed_.resolve(CleanupReport{true, {}});
    }
    std::vector<Task<CleanupReport>> tasks;
    for (const auto& instance : instances)
        tasks.push_back(instance.stopForShutdown());
    for (const auto& task : tasks) {
        auto receipt = task.thenOn(scheduler_, [closing](const Result<CleanupReport>& result) {
            if (result.hasValue()) {
                closing->report.quiescent = closing->report.quiescent && result.value().quiescent;
                closing->report.errors.insert(closing->report.errors.end(), result.value().errors.begin(), result.value().errors.end());
            } else {
                closing->report.quiescent = false;
                closing->report.errors.push_back(result.error());
            }
            if (--closing->pending == 0) {
                detail::shutdownReplacementScopes(closing->registry, true, closing->report);
                closing->promise.resolve(std::move(closing->report));
            }
        });
        detail::TaskAccess::observe(receipt, [blocked = blocked_](Task<void>::Snapshot result) {
            if (!result->hasValue()) blocked->store(true);
        });
    }
    return closed_.task();
}

/** @brief 复制登记信息，实例终结由清理完成入口处理。 */
Result<KernelSnapshot> detail::KernelControl::snapshot(KernelView view) const
{
    if (!scheduler_->isCurrentThread()) return Result<KernelSnapshot>::failure(makeError(ErrorCode::WrongThread, "snapshot requires owner thread"));
    KernelSnapshot snapshot{closing_, blocked_->load(), runtimes_.size(), {}, {}, limits_};
    for (const auto& entry : runtimes_) snapshot.names.push_back({entry.second.id(), entry.first});
    for (const auto& instance : members(view)) snapshot.instances.push_back(instance.snapshot().value());
    return Result<KernelSnapshot>::success(std::move(snapshot));
}
/** @brief 返回已有句柄，不启动新实例，也不允许跨内核按编号猜测归属。 */
Result<Instance> detail::KernelControl::findInstance(InstanceId id) const
{
    if (!scheduler_->isCurrentThread()) return Result<Instance>::failure(makeError(ErrorCode::WrongThread, "find instance requires owner thread"));
    auto found = instances_.find(id);
    if (!id.valid() || found == instances_.end())
        return Result<Instance>::failure(makeError(ErrorCode::InstanceDisposed, "instance not owned by kernel or already collected"));
    return Result<Instance>::success(found->second);
}
/** @brief 门面只持唯一内核账目；各入口先强持控制块，再进入可重入的调度边界。 */
Kernel::Kernel(std::shared_ptr<IScheduler> scheduler, KernelLimits limits)
    : control_(std::make_shared<detail::KernelControl>(std::move(scheduler), limits))
{
}
Result<Runtime> Kernel::registerPlugin(std::string name, Runtime::Activate activate,
                                       std::vector<ServiceRequirement> dependencies, std::vector<ServiceOutput> outputs)
{
    const auto control = control_;
    return control->registerPlugin(std::move(name), std::move(activate), std::move(dependencies), std::move(outputs));
}
Result<Runtime> Kernel::registerRuntime(std::string name, const Runtime& runtime)
{
    const auto control = control_;
    return control->registerRuntime(std::move(name), runtime);
}
ServiceRegistry Kernel::services() const
{
    const auto control = control_;
    return *control->services_;
}
Result<Instance> Kernel::mount(const Runtime& runtime, std::string config, RealmMap realms,
                               std::vector<ServiceRequirement> additionalDependencies, WorkloadId workload)
{
    const auto control = control_;
    return control->mountRoot({runtime, std::move(config), std::move(realms), std::move(additionalDependencies),
                               workload});
}
Result<PublicationGroup> Kernel::holdPublication() const
{
    const auto control = control_;
    return control->holdPublication();
}
Result<Instance> Kernel::mountHeld(const PublicationGroup& group, const Runtime& runtime, std::string config,
                                   RealmMap realms, std::vector<ServiceRequirement> additionalDependencies,
                                   WorkloadId workload)
{
    const auto control = control_;
    return control->mountRoot({runtime, std::move(config), std::move(realms), std::move(additionalDependencies),
                               workload}, &group);
}
Result<Instance> Kernel::remount(const Instance& previous)
{
    const auto control = control_;
    return control->remount(previous);
}
Task<CleanupReport> Kernel::close()
{
    const auto control = control_;
    return control->close();
}
Result<KernelSnapshot> Kernel::snapshot(KernelView view) const
{
    const auto control = control_;
    return control->snapshot(view);
}
Result<Instance> Kernel::findInstance(InstanceId id) const
{
    const auto control = control_;
    return control->findInstance(id);
}
Result<ReplacementClosure> Kernel::replacementClosure(const std::vector<RuntimeId>& requested) const
{
    const auto control = control_;
    return control->replacementClosure(requested);
}
bool Kernel::usesScheduler(const std::shared_ptr<IScheduler>& scheduler) const
{
    const auto control = control_;
    return control->scheduler_ == scheduler;
}
Result<ReplacementScope> Kernel::reserveReplacement(const std::vector<RuntimeId>& requested)
{
    const auto control = control_;
    return control->reserveReplacement(requested);
}
Result<std::vector<ReplacementScopeSnapshot>> Kernel::replacements() const
{
    const auto control = control_;
    return control->replacements();
}
Task<void> Kernel::whenReplacementReleased(OperationId operation) const
{
    const auto control = control_;
    return control->whenReplacementReleased(operation);
}
Result<void> Kernel::checkMount(const Runtime& runtime, const RealmMap& realms,
                                const std::vector<ServiceRequirement>& additionalDependencies, WorkloadId workload) const
{
    const auto control = control_;
    return control->checkMount(*control->services_, runtime, realms, additionalDependencies, workload);
}
} // namespace plugin_runtime
