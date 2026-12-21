/** @file instance.cpp
 * @brief 通过每代 EffectScope 屏障驱动配置收敛、失败回滚与实例终结。
 */
#include "instance_ownership_p.hpp"
#include "instance_state_p.hpp"
#include "kernel_p.hpp"
#include "lifecycle_p.hpp"
#include "replacement_scope_p.hpp"
#include "service_contract_p.hpp"
#include "service_p.hpp"
#include "state_p.hpp"
#include <plugin_runtime/instance.hpp>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <typeindex>
#include <utility>
#include <variant>
#include <vector>

namespace plugin_runtime::detail {
/** @brief 一次清理调用的访问窗口；完成可在工作线程原子撤销。 */
struct CleanupAccess {
    std::weak_ptr<IScheduler> scheduler;
    CleanupSnapshot snapshot;
    std::atomic_bool valid{true};
};
/** @brief 为每类标识分配进程内不复用编号，耗尽时拒绝分配。 */
template<class Tag> Id<Tag> allocateId()
{
    static std::atomic<std::uint64_t> next{0};
    auto value = next.load();
    do {
        if (value == std::numeric_limits<std::uint64_t>::max()) throw std::overflow_error("identity exhausted");
    } while (!next.compare_exchange_weak(value, value + 1));
    return Id<Tag>(value + 1);
}
OperationId nextOperationId()
{
    return allocateId<OperationTag>();
}

/** @brief 构造已失败的查询任务，不运行用户回调。 */
template<class T> Task<T> queryFailure(ErrorCode code, const char* message)
{
    Promise<T> result;
    result.reject(makeError(code, message));
    return result.task();
}
/** @brief 待观察代次保存阈值及 Promise，成功结果只借用实例的弱上下文。 */
struct ActiveContextWaiter {
    Epoch after;
    Promise<Context> promise;
};
/** @brief 仅在显式登记的代次保存运行值。读取端弱引用，不延长旧代回调的寿命。 */
struct ConfigBinding {
    std::weak_ptr<InstanceControl> instance;
    Epoch epoch;
    ConfigValue value;
    ConfigPrepare prepare;
    bool claimed = false;
};

/** @brief owner 线程单写的实例控制块；投递失败时保守固定所有权。 */
struct InstanceControl : std::enable_shared_from_this<InstanceControl> {
    std::shared_ptr<IScheduler> scheduler;
    EffectScope scope;
    std::optional<EffectScope> finalizers;
    std::vector<EffectToken> finalizerTokens;
    bool finalizing = false;
    std::shared_ptr<const Runtime::Activate> activate;
    std::shared_ptr<InstanceControl> pin;
    std::optional<EffectToken> activation;
    InstanceState state = InstanceState::Pending;
    bool stopping = false;
    std::atomic_bool lifecycleBlocked{false};
    std::atomic_bool notificationBlocked{false};
    Promise<void> ready;
    Promise<CleanupReport> stopped;
    Epoch epoch = 0;
    Epoch targetEpoch = 0;
    ConfigRevision revision = 1;
    std::string config;
    std::shared_ptr<ConfigBinding> configBinding;
    bool retiring = false;
    bool failed = false;
    bool queued = false;
    bool dirty = true;
    Promise<StableReport> target;
    InstanceId id = allocateId<InstanceTag>();
    RuntimeId runtime;
    OperationId operationId = allocateId<OperationTag>();
    std::optional<Promise<ActiveReport>> active;
    std::vector<ActiveContextWaiter> activeContexts;
    std::vector<std::shared_ptr<CommittedLease>> committed;
    std::shared_ptr<ServiceRegistry> services;
    std::weak_ptr<ReplacementScopeControl> replacement;
    /** @brief 根的登记来源与注入子的真实父互斥，独立实例没有 Kernel 来源。 */
    using Root = std::weak_ptr<KernelControl>;
    using Parent = std::weak_ptr<InstanceControl>;
    std::variant<std::monostate, Root, Parent> origin;
    WorkloadId workload;
    std::shared_ptr<const InstanceOwnerIdentity> hostOwner;
    std::vector<ServiceRequirement> dependencies;
    std::vector<ServiceRequirement> additionalDependencies;
    std::vector<ServiceOutput> declarations;
    RealmMap realms;
    std::vector<ProviderHandle> outputs;
    std::shared_ptr<ScheduledJob> subscription;
    std::optional<ErrorInfo> provisionError;
    std::optional<ErrorInfo> failure;
    std::vector<std::shared_ptr<InstanceControl>> children;
    std::optional<CleanupReport> retirementFailure;
    std::vector<ErrorInfo> childErrors;
    std::shared_ptr<const StateContract> stateContract;
    std::shared_ptr<const OwnedStateSnapshot> stateInput;
    std::weak_ptr<const StateAdmission> stateReceipt;
    Epoch stateReceiptEpoch = 0;
    std::optional<EpochState> epochState;
    bool callbackActive = false, retireDeferred = false;

    /** @brief 两类投递故障都永久进入诊断，丢弃通知不能覆盖同时到达的清理故障。 */
    bool deliveryBlocked() const noexcept
    {
        return lifecycleBlocked.load() || notificationBlocked.load();
    }

    /** @brief 清理失败或投递中断才阻止同一任务重建，普通激活失败允许静止后重试。 */
    bool quarantined() const noexcept
    {
        return retirementFailure || deliveryBlocked() || scope.faulted() || (finalizers && finalizers->faulted());
    }

    /** @brief 沿弱来源定位实际根和当前深度，独立实例不使用 Kernel 的预算。 */
    Result<void> admitChild(RuntimeId requested)
    {
        auto current = shared_from_this();
        std::size_t depth = 2;
        while (const auto* parent = std::get_if<Parent>(&current->origin)) {
            current = parent->lock();
            if (!current)
                return Result<void>::failure(makeError(ErrorCode::StaleContext, "parent expired"));
            ++depth;
        }
        const auto* root = std::get_if<Root>(&current->origin);
        if (!root)
            return Result<void>::success();
        const auto kernel = root->lock();
        if (!kernel || kernel->closing_)
            return Result<void>::failure(makeError(ErrorCode::ContextClosing, "kernel unavailable"));
        return kernel->admit(requested, workload, depth);
    }

    /** @brief 回调期间关闭准入但延后实际资源释放，返回后拒收重入失效的结果。 */
    template <class F> auto guardedCall(F action, const char* phase = "instance.state") -> decltype(action())
    {
        using Output = decltype(action());
        if (callbackActive)
            return Output::failure(makeError(ErrorCode::ContextClosing, "instance callback already in progress"));
        const auto captured = epoch;
        callbackActive = true;
        auto result = [&]() -> Output {
            try {
                return action();
            } catch (...) {
                auto error = makeError(ErrorCode::CallbackFailed, "instance callback threw");
                error.phase = phase;
                error.instance = id;
                return Output::failure(std::move(error));
            }
        }();
        callbackActive = false;
        if (std::exchange(retireDeferred, false))
            retire();
        if (captured != epoch || stopping || retiring || dirty || deliveryBlocked() || !scheduler->isOpen())
            return Output::failure(makeError(ErrorCode::ContextClosing, "instance callback invalidated"));
        return result;
    }

    Result<void> mutationAccess() const
    {
        auto own = replacementMutationAccess(replacement);
        if (!own.hasValue())
            return own;
        return services ? services->replacementProviderAccess(id) : Result<void>::success();
    }

    /** @brief 普通更新、原位更新和重试共用所属线程、换版、清理与修订门禁。 */
    Result<void> changeAccess(ConfigRevision expectedRevision, bool revise)
    {
        if (!scheduler->isCurrentThread()) return Result<void>::failure(makeError(ErrorCode::WrongThread, "update requires owner thread"));
        auto allowed = mutationAccess();
        if (!allowed.hasValue())
            return Result<void>::failure(allowed.error());
        if (services) {
            auto contract = services->replacementContractAccess(runtime, dependencies, declarations, realms);
            if (!contract.hasValue())
                return Result<void>::failure(contract.error());
        }
        if (stopping) return Result<void>::failure(makeError(ErrorCode::InstanceDisposed, "instance terminated"));
        if (!scheduler->isOpen()) return Result<void>::failure(makeError(ErrorCode::SchedulerClosed, "scheduler closed"));
        if (retirementFailure) return Result<void>::failure(makeError(ErrorCode::CleanupFailed, "old resources or children not released"));
        // 等待下游退出期间只能观察已启动的清理，不能用查询提前启动 close。
        if (retiring && scope.snapshot().value().closing) {
            auto report = scope.close().tryResult();
            if (report && report->hasValue() && !report->value().quiescent)
                return Result<void>::failure(makeError(ErrorCode::CleanupFailed, "old resources not released"));
        }
        if (expectedRevision != revision) return Result<void>::failure(makeError(ErrorCode::ConfigConflict, "revision mismatch"));
        if (revise && revision == std::numeric_limits<ConfigRevision>::max()) return Result<void>::failure(makeError(ErrorCode::InvalidArgument, "revision exhausted"));
        return Result<void>::success();
    }

    /** @brief 激活回执完成后才允许原位准备；准备或状态回调中不能嵌套提交。 */
    bool configurable() const
    {
        return state == InstanceState::Active && configBinding && !callbackActive && !quarantined() &&
               target.task().isReady() && business(epoch).hasValue();
    }

    /** @brief 在更改修订前终结上一目标，调用者已取得的回执保留原结果。 */
    void newOperation()
    {
        const auto next = allocateId<OperationTag>();
        target.resolve(StableReport{StableOutcome::Superseded, revision, targetEpoch});
        target = Promise<StableReport>();
        operationId = next;
        targetEpoch = 0;
    }

    /** @brief 未被观察时直接跳过。独立挂载即便借用同一注册表也不属于内核树。 */
    std::shared_ptr<LifecycleJournal> journal() const noexcept
    {
        if (!services || !services->control_->lifecycle) return {};
        const auto* current = this;
        std::shared_ptr<InstanceControl> owner;
        while (const auto* parent = std::get_if<Parent>(&current->origin)) {
            owner = parent->lock();
            if (!owner) return {};
            current = owner.get();
        }
        return std::holds_alternative<Root>(current->origin) ? services->control_->lifecycle : nullptr;
    }

    /** @brief 仅向所属内核写入本代事实，不传递配置、错误正文和能力。 */
    void record(LifecycleKind kind, std::optional<ErrorCode> error = {}, BindingId binding = {}) const noexcept
    {
        recordLifecycle(journal(), {0, kind, id, epoch, operationId, binding, error});
    }

    /** @brief 依赖退役立即关闭本代业务，保留最新配置并等待可恢复目标。 */
    void invalidate()
    {
        if (stopping || retiring) return;
        if (!dirty) newOperation();
        dirty = true;
        retire();
    }

    /** @brief 将服务固定到本代，并为托管注册表连接失效传播。 */
    Result<std::shared_ptr<CommittedLease>> commit(const ServiceRegistry& registry, const ServiceKey& key, std::type_index type)
    {
        for (const auto& lease : committed) if (matchesCommitted(lease, key, type, registry.control_)) return Result<std::shared_ptr<CommittedLease>>::success(lease);
        std::weak_ptr<InstanceControl> weak = shared_from_this();
        const auto captured = epoch;
        std::function<void()> invalidated;
        if (services && services->control_ == registry.control_) invalidated = [weak] { if (auto self = weak.lock()) self->invalidate(); };
        const auto& view = services && services->control_ == registry.control_ ? *services : registry;
        auto lease = view.commitErased(
            key, type, scheduler, id, epoch,
            [weak, captured] {
                auto self = weak.lock();
                return self ? self->business(captured)
                            : Result<void>::failure(makeError(ErrorCode::StaleContext, "instance expired"));
            },
            std::move(invalidated), true);
        if (lease.hasValue()) {
            committed.push_back(lease.value());
            record(LifecycleKind::LeaseAcquired, {}, lease.value()->binding->id);
        }
        return lease;
    }

    /** @brief 在激活作用域内保留输出，插件不获得发布或释放控制。 */
    Result<BindingId> provide(ServiceKey key, std::shared_ptr<void> object, std::type_index type)
    {
        LifecycleTurn turn(journal());
        if (!services) return Result<BindingId>::failure(makeError(ErrorCode::InvalidArgument, "no managed registry"));
        if (state != InstanceState::Loading) return Result<BindingId>::failure(makeError(ErrorCode::InvalidArgument, "provide requires activation setup"));
        ServiceMetadata metadata;
        {
            auto found = std::find_if(declarations.begin(), declarations.end(), [&](const ServiceOutput& output) {
                const auto resolved = realms.resolve(output.key);
                return !(resolved < key) && !(key < resolved);
            });
            if (found == declarations.end() || found->type != type) {
                auto error = makeError(found == declarations.end() ? ErrorCode::ProvisionIncomplete : ErrorCode::DependencyVersion,
                    "undeclared or incorrectly typed output: " + key.name);
                provisionError.emplace(error);
                return Result<BindingId>::failure(std::move(error));
            }
            metadata = found->metadata;
        }
        auto staged = services->stageErased(std::move(key), std::move(object), type, std::move(metadata), id, epoch, operationId);
        if (!staged.hasValue()) { provisionError.emplace(staged.error()); return Result<BindingId>::failure(staged.error()); }
        auto output = staged.value();
        const auto binding = output.snapshot().value().id;
        outputs.push_back(std::move(output));
        outputs.back().markManaged();
        return Result<BindingId>::success(binding);
    }

    /** @brief 校验本代业务入口；清理中也不能用捕获的普通引用发起新调用。 */
    Result<void> business(Epoch captured) const
    {
        if (!scheduler->isCurrentThread()) return Result<void>::failure(makeError(ErrorCode::WrongThread, "context requires owner thread"));
        if (!scheduler->isOpen()) return Result<void>::failure(makeError(ErrorCode::SchedulerClosed, "scheduler closed"));
        if (!replacementAllowsBusiness(replacement, services ? services->publication_ : nullptr))
            return Result<void>::failure(makeError(ErrorCode::ContextClosing, "replacement business frozen"));
        if (services) {
            auto access = services->publicationAccess();
            if (!access.hasValue())
                return access;
        }
        if (epoch != captured) return Result<void>::failure(makeError(ErrorCode::StaleContext, "old epoch"));
        if (stopping || retiring || dirty) return Result<void>::failure(makeError(ErrorCode::ContextClosing, "epoch closing"));
        for (const auto& effect : scope.snapshot().value().effects)
            if (effect.cleanupPending) return Result<void>::failure(makeError(ErrorCode::ContextClosing, "cleanup in progress"));
        return Result<void>::success();
    }

    /** @brief 创建独立资源作用域。 */
    InstanceControl(std::shared_ptr<IScheduler> target, std::shared_ptr<const Runtime::Activate> callback)
        : scheduler(std::move(target)), scope(scheduler), activate(std::move(callback))
    {}

    /** @brief 保留所有权并监视内部 continuation 的投递。 */
    void watch(const Task<void>& receipt)
    {
        std::weak_ptr<InstanceControl> weak = shared_from_this();
        TaskAccess::observe(receipt, [weak](Task<void>::Snapshot result) {
            if (!result->hasValue()) if (auto self = weak.lock()) self->lifecycleBlocked.store(true);
        });
    }

    /** @brief 初次激活和配置操作需要生命周期回执，注册表重检只报告通知投递故障。 */
    enum class Trigger { Lifecycle, Registry };

    /** @brief 每个实例合并尚未执行的请求，启动时读取最新声明。 */
    void enqueue(Trigger trigger = Trigger::Lifecycle)
    {
        if (queued) return;
        queued = true;
        auto self = shared_from_this();
        const auto rejected = [self, trigger] {
            auto& blocked = trigger == Trigger::Registry ? self->notificationBlocked : self->lifecycleBlocked;
            blocked.store(true);
        };
        try {
            if (!scheduler->post({[self] { self->queued = false; self->start(); }, rejected}))
                rejected();
        } catch (...) { rejected(); }
    }

    /** @brief 静止后先摘掉唯一的强所有权，外部旧句柄仍保有原始弱来源。 */
    void detach()
    {
        if (const auto* root = std::get_if<Root>(&origin)) {
            if (const auto kernel = root->lock())
                kernel->retireRoot(id);
        } else if (const auto* parent = std::get_if<Parent>(&origin)) {
            if (const auto owner = parent->lock()) {
                auto& siblings = owner->children;
                siblings.erase(std::remove_if(siblings.begin(), siblings.end(),
                                              [this](const auto& child) { return child.get() == this; }),
                               siblings.end());
            }
        }
    }

    /** @brief 退役屏障属于本次换版，不能复用实例永久停止的回执。 */
    void finishSubscription(const CleanupReport& report)
    {
        const auto claim = replacement.lock();
        if (!claim || !claim->selection.subscriptions || claim->state != ReplacementScopeState::Stopping) return;
        const auto pending = claim->selection.subscriptions->barriers.find(id);
        if (pending != claim->selection.subscriptions->barriers.end()) pending->second.resolve(report);
    }

    /** @brief 资源清理及租约调用均静止后，释放 committed 并收敛实例目标。 */
    void finishRetire(const CleanupReport& report)
    {
        LifecycleTurn turn(journal());
        for (const auto& lease : committed) {
            const auto binding = lease->binding->id;
            releaseCommitted(lease);
            record(LifecycleKind::LeaseReleased, {}, binding);
        }
        committed.clear();
        children.clear();
        finalizers.reset();
        finalizing = false;
        retiring = false;
        if (stopping) {
            activate.reset();
            stateContract.reset();
            stateInput.reset();
            subscription.reset();
            if (services) services->forgetInstance(id);
            state = InstanceState::Disposed;
            detach();
            record(LifecycleKind::Disposed);
            pin.reset();
            target.resolve(StableReport{StableOutcome::Disposed, revision, targetEpoch});
            stopped.resolve(report);
        } else if (dirty) {
            scope = EffectScope(scheduler);
            enqueue();
        } else {
            state = InstanceState::Failed;
            record(LifecycleKind::RolledBack);
            target.resolve(StableReport{StableOutcome::Failed, revision, epoch});
        }
        finishSubscription(report);
    }

    /** @brief 子实例或本代清理未静止时保留资源，并向当前目标及后到 stop 报告。 */
    void failRetire(const CleanupReport& report)
    {
        LifecycleTurn turn(journal());
        auto error = makeError(ErrorCode::CleanupFailed, "epoch or child cleanup did not quiesce");
        error.causes = report.errors;
        failure.emplace(std::move(error));
        retirementFailure.emplace(report);
        record(LifecycleKind::CleanupFailed, ErrorCode::CleanupFailed);
        target.resolve(StableReport{StableOutcome::Failed, revision, targetEpoch});
        if (stopping) stopped.resolve(report);
        finishSubscription(report);
    }

    /** @brief 后登记者先释放，任何失败都保留尚未执行的所有者，不越过失败继续析构。 */
    void advanceFinalizers(CleanupReport report)
    {
        auto self = shared_from_this();
        if (!finalizerTokens.empty()) {
            watch(finalizerTokens.back().close().thenOn(scheduler, [self, report = std::move(report)](
                                                                       const Result<CleanupReport>& result) mutable {
                if (!result.hasValue()) {
                    self->lifecycleBlocked.store(true);
                    return;
                }
                report.errors.insert(report.errors.end(), result.value().errors.begin(), result.value().errors.end());
                if (!result.value().quiescent) {
                    report.quiescent = false;
                    self->failRetire(report);
                    return;
                }
                self->finalizerTokens.pop_back();
                self->advanceFinalizers(std::move(report));
            }));
            return;
        }
        watch(finalizers->close().thenOn(scheduler, [self, report = std::move(report)](
                                                        const Result<CleanupReport>& result) mutable {
            if (!result.hasValue()) {
                self->lifecycleBlocked.store(true);
                return;
            }
            report.quiescent = report.quiescent && result.value().quiescent;
            if (report.quiescent)
                self->finishRetire(report);
            else {
                report.errors.insert(report.errors.end(), result.value().errors.begin(), result.value().errors.end());
                self->failRetire(report);
            }
        }));
    }
    /** @brief 主资源静止后先释放服务对象，再开始末尾所有者清理。 */
    void finishFinalizers(CleanupReport report)
    {
        activation.reset();
        epochState.reset();
        if (configBinding) {
            // 外线程可能短暂锁定弱句柄，运行值和回调仍必须在 owner 线程释放。
            configBinding->prepare = {};
            configBinding->value.reset();
            configBinding.reset();
        }
        for (const auto& output : outputs) {
            auto released = output.release();
            if (!released.hasValue()) {
                lifecycleBlocked.store(true);
                return;
            }
        }
        outputs.clear();
        if (!finalizers) {
            finishRetire(report);
            return;
        }
        finalizing = true;
        advanceFinalizers(std::move(report));
    }

    /** @brief 消费者和子实例全部退出后才启动提供者自己的 effect 清理。 */
    void beginCleanup()
    {
        auto self = shared_from_this();
        watch(scope.close().thenOn(scheduler, [self](const Result<CleanupReport>& result) {
            if (!result.hasValue()) { self->lifecycleBlocked.store(true); return; }
            auto report = result.value();
            report.errors.insert(report.errors.begin(), self->childErrors.begin(), self->childErrors.end());
            if (!result.value().quiescent) {
                self->failRetire(report);
                return;
            }
            self->watch(
                drainCommitted(self->committed).thenOn(self->scheduler, [self, report](const Result<void>& drained) {
                    if (drained.hasValue())
                        self->finishFinalizers(report);
                    else
                        self->lifecycleBlocked.store(true);
                }));
        }));
    }

    /** @brief 先广播取消与依赖失效，再等待输出的全部消费者，最后清理自身。 */
    void retire()
    {
        LifecycleTurn turn(journal());
        if (retiring) return;
        if (callbackActive) {
            retireDeferred = true;
            return;
        }
        retiring = true;
        if (active)
            active->reject(makeError(ErrorCode::OperationCancelled, "epoch retired before activation"));
        if (failure && !target.task().isReady() && (state == InstanceState::Loading || state == InstanceState::Failed))
            record(LifecycleKind::Failed, failure->code);
        state = InstanceState::Unloading;
        record(LifecycleKind::Retiring);
        scope.requestCancel();
        std::vector<Task<CleanupReport>> childTasks;
        // 子停止可以重入。固定广播集合，摘账不会使尚未请求停止的兄弟被跳过。
        const auto stoppingChildren = children;
        for (const auto& child : stoppingChildren)
            childTasks.push_back(child->stop());
        for (const auto& output : outputs)
            output.retireForCleanup();
        auto pending = std::make_shared<std::size_t>(outputs.size());
        Promise<void> unused;
        if (outputs.empty()) unused.resolve();
        for (const auto& output : outputs) {
            TaskAccess::observe(output.whenUnused(), [pending, unused](Task<void>::Snapshot result) {
                if (!result->hasValue()) { unused.reject(result->error()); return; }
                if (--*pending == 0) unused.resolve();
            });
        }
        auto self = shared_from_this();
        Promise<CleanupReport> childrenDone;
        auto childPending = std::make_shared<std::size_t>(childTasks.size());
        auto childReport = std::make_shared<CleanupReport>(CleanupReport{true, {}});
        if (childTasks.empty()) childrenDone.resolve(*childReport);
        for (const auto& task : childTasks) {
            TaskAccess::observe(task, [childPending, childReport, childrenDone](Task<CleanupReport>::Snapshot result) {
                if (result->hasValue()) {
                    childReport->quiescent = childReport->quiescent && result->value().quiescent;
                    childReport->errors.insert(childReport->errors.end(), result->value().errors.begin(), result->value().errors.end());
                } else { childReport->quiescent = false; childReport->errors.push_back(result->error()); }
                if (--*childPending == 0) childrenDone.resolve(*childReport);
            });
        }
        watch(childrenDone.task().thenOn(scheduler, [self, unused](const Result<CleanupReport>& result) {
            if (!result.hasValue()) { self->lifecycleBlocked.store(true); return; }
            if (!result.value().quiescent) { self->failRetire(result.value()); return; }
            self->childErrors = result.value().errors;
            self->watch(unused.task().thenOn(self->scheduler, [self](const Result<void>& available) {
                if (available.hasValue()) self->beginCleanup();
                else self->lifecycleBlocked.store(true);
            }));
        }));
    }

    /** @brief 只通知成功瞬间的观察快照，保留原登记以允许重入 stop 立即取消其余观察。 */
    void publishContext(const Context& context, Epoch publishedEpoch, const std::vector<ActiveContextWaiter>& waiting)
    {
        for (const auto& waiter : waiting) {
            if (waiter.after < publishedEpoch)
                waiter.promise.resolve(context);
        }
        activeContexts.erase(
            std::remove_if(activeContexts.begin(), activeContexts.end(),
                           [](const ActiveContextWaiter& waiter) { return waiter.promise.task().isReady(); }),
            activeContexts.end());
    }
    /** @brief 请求关闭，只有确认静止才能解除实例所有权 pin。 */
    Task<CleanupReport> stop()
    {
        if (!stopping) {
            stopping = true;
            auto waiting = std::exchange(activeContexts, {});
            for (const auto& waiter : waiting)
                waiter.promise.reject(
                    makeError(ErrorCode::OperationCancelled, "instance stopped before next activation"));
            ready.reject(makeError(ErrorCode::OperationCancelled, "instance stopped during activation"));
            if (retirementFailure) {
                auto self = shared_from_this();
                watch(completedTask().thenOn(scheduler, [self](const Result<void>&) { self->stopped.resolve(*self->retirementFailure); }));
                return stopped.task();
            }
            if (retiring) {
                // 已完成但未静止的清理也必须能被后到 stop 观察。
                auto self = shared_from_this();
                auto existing = scope.snapshot().value().closing;
                if (existing) watch(scope.close().thenOn(scheduler, [self](const Result<CleanupReport>& result) {
                    if (result.hasValue() && !result.value().quiescent) {
                        self->target.resolve(StableReport{StableOutcome::Failed, self->revision, self->targetEpoch});
                        self->stopped.resolve(result.value());
                    }
                }));
            } else retire();
        }
        return stopped.task();
    }

    /** @brief 预检失败形成新的收敛操作，已返回的 Pending 结果保持历史语义。 */
    void failPreflight(const ErrorInfo& error)
    {
        if (auto previous = target.task().tryResult())
            if (previous->hasValue() && previous->value().outcome == StableOutcome::PendingMissingDependency) newOperation();
        failed = true;
        dirty = false;
        state = InstanceState::Failed;
        failure.emplace(error);
        record(LifecycleKind::Failed, error.code);
        ready.reject(error);
        target.resolve(StableReport{StableOutcome::Failed, revision, 0});
    }

    /** @brief 在队列中登记激活屏障，setup 同步重入 stop 也受其保护。 */
    void start()
    {
        LifecycleTurn turn(journal());
        if (stopping || retiring || callbackActive || !dirty) return;
        if (!replacementAllowsActivation(replacement, services ? services->publication_ : nullptr))
            return;
        if (services && !services->replacementContractAccess(runtime, dependencies, declarations, realms).hasValue())
            return;
        failure.reset();
        childErrors.clear();
        if (!dependencies.empty() && !services) {
            failPreflight(makeError(ErrorCode::InvalidArgument, "declared dependencies require managed registry"));
            return;
        }
        if (services) {
            auto graph = services->checkDeclarations(id);
            if (!graph.hasValue()) {
                failPreflight(graph.error());
                return;
            }
        }
        for (const auto& dependency : dependencies) {
            auto binding = services->findErased(realms.resolve(dependency.key), dependency.type, dependency.minimumMinor, dependency.capabilities);
            if (!binding.hasValue()) {
                if (binding.error().code == ErrorCode::DependencyMissing) {
                    state = InstanceState::Pending;
                    if (!target.task().isReady()) record(LifecycleKind::Waiting, binding.error().code);
                    target.resolve(StableReport{StableOutcome::PendingMissingDependency, revision, 0});
                } else {
                    failPreflight(binding.error());
                }
                return;
            }
        }
        if (auto previous = target.task().tryResult())
            if (previous->hasValue() && previous->value().outcome == StableOutcome::PendingMissingDependency) newOperation();
        dirty = false;
        failed = false;
        provisionError.reset();
        if (epoch == std::numeric_limits<Epoch>::max()) {
            failure.emplace(makeError(ErrorCode::InvalidArgument, "epoch exhausted"));
            ready.reject(makeError(ErrorCode::InvalidArgument, "epoch exhausted"));
            target.resolve(StableReport{StableOutcome::Failed, revision, epoch});
            failed = true;
            state = InstanceState::Failed;
            record(LifecycleKind::Failed, failure->code);
            return;
        }
        ++epoch;
        if (!stateReceiptEpoch && !stateReceipt.expired())
            stateReceiptEpoch = epoch;
        targetEpoch = epoch;
        active.emplace();
        const auto captured = epoch;
        state = InstanceState::Loading;
        record(LifecycleKind::Activating);
        epochState.emplace(stateContract, std::move(stateInput));
        stateInput.reset();
        for (const auto& dependency : dependencies) {
            auto lease = commit(*services, realms.resolve(dependency.key), dependency.type);
            if (!lease.hasValue()) {
                failure.emplace(lease.error());
                ready.reject(lease.error()); active->reject(lease.error());
                failed = true; retire(); return;
            }
        }
        auto self = shared_from_this();
        auto accepted = scope.effect(
            [self, captured](EffectSetupContext) {
                auto prepared = self->guardedCall([&] { return self->epochState->prepare(); });
                if (!prepared.hasValue())
                    return failedTask(prepared.error());
                return (*self->activate)(Context(self, captured, self->revision, self->config, self->realms));
            },
            "instance.activation");
        if (!accepted.hasValue()) { failure.emplace(accepted.error()); ready.reject(accepted.error()); stop(); return; }
        activation.emplace(accepted.value());
        watch(activation->ready().thenOn(scheduler, [self, captured](const Result<void>& result) {
            LifecycleTurn delivery(self->journal());
            if (self->stopping || self->retiring || self->dirty || self->epoch != captured) return;
            if (result.hasValue()) {
                auto stateReady = self->epochState->ready();
                if (!self->provisionError && !stateReady.hasValue())
                    self->provisionError.emplace(stateReady.error());
                if (!self->provisionError) for (const auto& declaration : self->declarations) {
                    if (!declaration.required) continue;
                    const auto key = self->realms.resolve(declaration.key);
                    const bool present = std::any_of(self->outputs.begin(), self->outputs.end(), [&](const ProviderHandle& output) {
                        const auto actual = output.snapshot().value().key;
                        return !(actual < key) && !(key < actual);
                    });
                    if (!present) {
                        self->provisionError.emplace(makeError(ErrorCode::ProvisionIncomplete, "required output missing: " + key.name));
                        break;
                    }
                }
                if (!self->provisionError) for (const auto& output : self->outputs) {
                    auto published = output.publish();
                    if (!published.hasValue()) { self->provisionError.emplace(published.error()); break; }
                }
                if (self->provisionError) {
                    self->failure.emplace(*self->provisionError);
                    self->ready.reject(*self->provisionError);
                    self->active->reject(*self->provisionError);
                    self->failed = true; self->retire(); return;
                }
                self->state = InstanceState::Active;
                self->record(LifecycleKind::Activated);
                const auto waiting = self->activeContexts;
                std::optional<Context> published;
                if (!waiting.empty())
                    published.emplace(Context(self, captured, self->revision, self->config, self->realms));
                self->ready.resolve();
                self->active->resolve(ActiveReport{self->id, captured, self->revision});
                self->target.resolve(StableReport{StableOutcome::Active, self->revision, captured});
                if (published)
                    self->publishContext(*published, captured, waiting);
            } else {
                self->state = InstanceState::Failed;
                self->failure.emplace(result.error());
                self->ready.reject(result.error());
                self->active->reject(result.error());
                // 失败也要等待所有业务 effect 回滚，不能只释放激活组。
                self->failed = true;
                self->retire();
            }
        }));
    }
};
} // namespace plugin_runtime::detail

namespace plugin_runtime {
OperationId allocateOperationId()
{
    return detail::nextOperationId();
}

Result<void> Context::state(StateParticipant participant) const
{
    auto self = control_.lock();
    if (!self)
        return Result<void>::failure(makeError(ErrorCode::StaleContext, "instance expired"));
    auto allowed = self->business(epoch_);
    if (!allowed.hasValue())
        return allowed;
    if (self->state != InstanceState::Loading || !self->epochState)
        return Result<void>::failure(makeError(ErrorCode::InvalidArgument, "state registration requires activation"));
    auto bound = self->guardedCall([&] { return self->epochState->bind(std::move(participant)); });
    if (!bound.hasValue())
        self->provisionError.emplace(bound.error());
    return bound;
}
Result<std::optional<StateSchema>> detail::InstanceStateAccess::schema(const Instance& instance)
{
    using Output = Result<std::optional<StateSchema>>;
    const auto self = instance.control_;
    if (!self)
        return Output::failure(makeError(ErrorCode::InvalidArgument, "missing state owner"));
    if (!self->scheduler->isCurrentThread())
        return Output::failure(makeError(ErrorCode::WrongThread, "state description requires owner thread"));
    return Output::success(self->stateContract ? std::optional<StateSchema>(self->stateContract->schema)
                                               : std::nullopt);
}
Result<std::optional<StateSnapshot>> detail::InstanceStateAccess::capture(const ReplacementScope& scope,
                                                                          const Instance& instance)
{
    using Output = Result<std::optional<StateSnapshot>>;
    const auto claim = scope.control_;
    const auto self = instance.control_;
    if (!claim || !self)
        return Output::failure(makeError(ErrorCode::InvalidArgument, "missing state owner"));
    auto allowed = claim->check();
    if (!allowed.hasValue())
        return Output::failure(allowed.error());
    const auto at = claim->selection.instances.find(self->id);
    if (claim->state != ReplacementScopeState::Frozen || at == claim->selection.instances.end() ||
        at->second.control_ != self || self->replacement.lock() != claim || self->state != InstanceState::Active ||
        self->stopping || self->retiring || self->dirty || self->deliveryBlocked() || !self->epochState)
        return Output::failure(makeError(ErrorCode::ContextClosing, "state capture requires a frozen active member"));
    auto captured = self->guardedCall([&] { return self->epochState->capture(); });
    if (!captured.hasValue())
        return captured;
    auto current = claim->check();
    if (!current.hasValue())
        return Output::failure(current.error());
    if (claim->state != ReplacementScopeState::Frozen || self->replacement.lock() != claim)
        return Output::failure(makeError(ErrorCode::ContextClosing, "state scope changed during capture"));
    return captured;
}
Result<detail::StateImportReceipt> detail::InstanceStateAccess::receipt(const Instance& instance)
{
    using Output = Result<StateImportReceipt>;
    const auto self = instance.control_;
    if (!self)
        return Output::failure(makeError(ErrorCode::InvalidArgument, "missing state member"));
    auto receipt = self->stateReceipt.lock();
    auto owner = receipt ? receipt->owner.lock() : nullptr;
    if (owner && std::this_thread::get_id() != owner->ownerThread)
        return Output::failure(makeError(ErrorCode::WrongThread, "state receipt requires owner"));
    if (!owner || (owner->state != ReplacementScopeState::Staging && owner->state != ReplacementScopeState::Prepared) ||
        !owner->statePlan || !owner->ownsStageView(receipt->publication.lock()) ||
        !owner->statePlan->members.count(receipt->member.key) ||
        owner->statePlan->members.at(receipt->member.key) != receipt || !receipt->claimed ||
        self->stateReceiptEpoch != self->epoch || self->state != InstanceState::Active || self->stopping ||
        self->retiring || self->dirty || self->deliveryBlocked() || !self->epochState ||
        !self->epochState->ready().hasValue() || (receipt->member.input && !self->epochState->imported()))
        return Output::failure(
            makeError(ErrorCode::ConfigConflict, "member did not import this phase state in its actual epoch"));
    return Output::success({owner->operation, receipt->member.key, self->epoch});
}
/** @brief 资源命名先验证 owner/epoch/门禁，避免用旧 Context 创建新贡献。 */
Result<ContextIdentity> Context::identity() const
{
    auto self = control_.lock();
    if (!self) return Result<ContextIdentity>::failure(makeError(ErrorCode::StaleContext, "instance expired"));
    auto allowed = self->business(epoch_);
    if (!allowed.hasValue()) return Result<ContextIdentity>::failure(allowed.error());
    return Result<ContextIdentity>::success({self->id, epoch_});
}
Result<ContextSource> Context::source() const
{
    using Output = Result<ContextSource>;
    const auto self = control_.lock();
    if (!self)
        return Output::failure(makeError(ErrorCode::StaleContext, "instance expired"));
    auto allowed = self->business(epoch_);
    if (!allowed.hasValue())
        return Output::failure(allowed.error());
    ContextSource source{self->id, self->runtime, epoch_, {}};
    const auto claim = self->replacement.lock();
    const auto publication = self->services ? self->services->publication_ : nullptr;
    if (claim && claim->stageOpen(publication) && claim->staged.count(self->id))
        source.replacement = claim->operation;
    return Output::success(std::move(source));
}
/** @brief 事件记录只捕获弱实例与代次，分发时重新检查退役及清理权限。 */
Result<std::function<Result<void>()>> Context::eventGuard(const std::shared_ptr<IScheduler>& scheduler) const
{
    using Output = Result<std::function<Result<void>()>>;
    auto self = control_.lock();
    if (!self) return Output::failure(makeError(ErrorCode::StaleContext, "instance expired"));
    auto allowed = self->business(epoch_);
    if (!allowed.hasValue()) return Output::failure(allowed.error());
    if (self->scheduler != scheduler) return Output::failure(makeError(ErrorCode::InvalidArgument, "resource adapter requires same scheduler"));
    return Output::success([weak = control_, captured = epoch_] {
        auto owner = weak.lock();
        return owner ? owner->business(captured) : Result<void>::failure(makeError(ErrorCode::StaleContext, "event owner expired"));
    });
}
/** @brief 呈现只读原发布状态；业务门禁仍由 eventGuard 在实际入口重新验证。 */
Result<Context::Presentation> Context::presentation(const std::shared_ptr<IScheduler>& scheduler,
                                                    ScheduledJob changed) const
{
    using Output = Result<Presentation>;
    const auto self = control_.lock();
    if (!self)
        return Output::failure(makeError(ErrorCode::StaleContext, "instance expired"));
    auto allowed = self->business(epoch_);
    if (!allowed.hasValue())
        return Output::failure(allowed.error());
    if (self->scheduler != scheduler)
        return Output::failure(makeError(ErrorCode::InvalidArgument, "resource adapter requires same scheduler"));
    const auto publication = self->services ? self->services->publication_ : nullptr;
    const bool observePublication = publication && (publication->state != PublicationState::Published ||
                                                    publication->notifying || publication->deliveryBlocked);
    if (observePublication && !changed.run)
        return Output::failure(makeError(ErrorCode::InvalidArgument, "publication observation requires a callback"));
    Presentation result;
    result.visible = [weak = control_, captured = epoch_, thread = std::this_thread::get_id(),
                      publication = std::weak_ptr<detail::PublicationControl>(publication),
                      grouped = static_cast<bool>(publication)]() noexcept {
        if (std::this_thread::get_id() != thread)
            return false;
        const auto owner = weak.lock();
        if (!owner || owner->epoch != captured || owner->stopping || owner->retiring || owner->dirty)
            return false;
        if (!grouped)
            return true;
        const auto group = publication.lock();
        return group && group->state == PublicationState::Published && !group->notifying && !group->deliveryBlocked;
    };
    result.publication = [publication = std::shared_ptr<const detail::PublicationControl>(publication),
                          thread = std::this_thread::get_id()]() -> Result<std::optional<bool>> {
        using Outcome = Result<std::optional<bool>>;
        if (std::this_thread::get_id() != thread)
            return Outcome::failure(makeError(ErrorCode::WrongThread, "publication history requires owner thread"));
        if (!publication)
            return Outcome::success(true);
        if (publication->state == PublicationState::Aborted)
            return Outcome::success(false);
        if (publication->state == PublicationState::Open || publication->notifying)
            return Outcome::success(std::nullopt);
        if (publication->deliveryBlocked)
            return Outcome::failure(makeError(ErrorCode::SchedulerClosed, "publication notification delivery failed"));
        return Outcome::success(true);
    };
    if (observePublication)
        result.observation = self->services->watch(std::move(changed));
    // 接管通知闭包期间也可能重入；失效时释放刚登记的令牌，不交付过期适配能力。
    const auto current = self->business(epoch_);
    return current.hasValue() ? Output::success(std::move(result)) : Output::failure(current.error());
}
Task<ActiveReport> Context::awaitActive() const
{
    auto owner = control_.lock();
    if (!owner) return detail::queryFailure<ActiveReport>(ErrorCode::StaleContext, "instance expired");
    const auto alive = owner->business(epoch_);
    if (alive.hasValue()) return Instance(std::move(owner)).awaitActive(epoch_);
    Promise<ActiveReport> result;
    result.reject(alive.error());
    return result.task();
}

/** @brief 子实例沿用父视图与索引，排队激活前即纳入父代所有权。 */
Result<Instance> Context::inject(const Runtime& runtime, std::string config,
                                 std::vector<ServiceRequirement> additionalDependencies,
                                 std::optional<StateSnapshot> state) const
{
    return injectWithState(runtime, std::move(config), std::move(additionalDependencies), std::move(state), {});
}
Result<Instance> Context::injectWithState(const Runtime& runtime, std::string config,
                                          std::vector<ServiceRequirement> additionalDependencies,
                                          std::optional<StateSnapshot> state,
                                          std::shared_ptr<detail::StateAdmission> admission) const
{
    auto self = control_.lock();
    if (!self) return Result<Instance>::failure(makeError(ErrorCode::StaleContext, "instance expired"));
    auto allowed = self->business(epoch_);
    if (!allowed.hasValue()) return Result<Instance>::failure(allowed.error());
    if (!detail::replacementViewAllowsStage(self->services ? self->services->publication_ : nullptr)) {
        auto mutableAccess = detail::replacementMutationAccess(self->replacement);
        if (!mutableAccess.hasValue())
            return Result<Instance>::failure(mutableAccess.error());
    }
    auto capacity = self->admitChild(runtime.id());
    if (!capacity.hasValue())
        return Result<Instance>::failure(capacity.error());
    if (self->services) {
        auto admitted = self->services->replacementMountAccess(runtime, realms_, additionalDependencies);
        if (!admitted.hasValue())
            return Result<Instance>::failure(admitted.error());
    }
    try {
        const auto scope = self->replacement.lock();
        std::optional<InstanceId> observer;
        if (scope && scope->selection.subscriptions && !scope->selection.subscriptions->observers.empty() &&
            detail::replacementViewAllowsStage(self->services ? self->services->publication_ : nullptr) &&
            std::holds_alternative<detail::InstanceControl::Root>(self->origin)) {
            const bool plain = !admission && !state && config.empty() && additionalDependencies.empty();
            auto match = scope->matchObserver(self->runtime, runtime, realms_, plain);
            if (!match.hasValue()) return Result<Instance>::failure(match.error());
            observer = match.value();
        }
        // 观察者使用普通注册表，受同一预约冻结，发布组提交并解除预约后才能取得外部服务。
        const auto registry = observer ? scope->kernel->services_ : self->services;
        auto child = Instance::prepareMount({runtime, std::move(config), realms_, std::move(additionalDependencies),
                                             self->workload, self->hostOwner, std::move(state), std::move(admission)},
                                            self->scheduler, registry, self);
        if (observer) {
            scope->registerStage(child);
            scope->selection.subscriptions->observers.at(*observer).rebound = child.control_->id;
        }
        if (self->services) self->services->attachParent(child.control_->id, self->id);
        self->children.push_back(child.control_);
        child.startMount();
        return Result<Instance>::success(std::move(child));
    } catch (const std::invalid_argument& error) {
        return Result<Instance>::failure(makeError(ErrorCode::InvalidArgument, error.what()));
    }
}
/** @brief 保留父视图的其余覆盖项，只有当前代业务有效时允许派生。 */
Result<Context> Context::isolate(std::string name, RealmId realm) const
{
    auto self = control_.lock();
    if (!self) return Result<Context>::failure(makeError(ErrorCode::StaleContext, "instance expired"));
    auto allowed = self->business(epoch_);
    if (!allowed.hasValue()) return Result<Context>::failure(allowed.error());
    if (!self->services || !self->services->containsRealm(realm)) return Result<Context>::failure(makeError(ErrorCode::InvalidArgument, "foreign realm"));
    auto derived = realms_.isolate(std::move(name), realm);
    if (!derived.hasValue()) return Result<Context>::failure(derived.error());
    return Result<Context>::success(Context(control_, epoch_, revision_, config_, derived.value()));
}
/** @brief 托管输出也受本代业务权限检查，停止后不得新增绑定。 */
Result<BindingId> Context::provideErased(ServiceKey key, std::shared_ptr<void> object, std::type_index type) const
{
    auto self = control_.lock();
    if (!self) return Result<BindingId>::failure(makeError(ErrorCode::StaleContext, "instance expired"));
    auto allowed = self->business(epoch_);
    if (!allowed.hasValue()) return Result<BindingId>::failure(allowed.error());
    return self->provide(realms_.resolve(std::move(key)), std::move(object), type);
}

Result<ServiceRegistry> Context::managedRegistry() const
{
    auto self = control_.lock();
    if (!self || !self->services)
        return Result<ServiceRegistry>::failure(makeError(ErrorCode::StaleContext, "managed registry unavailable"));
    auto allowed = self->business(epoch_);
    return allowed.hasValue() ? Result<ServiceRegistry>::success(*self->services)
                              : Result<ServiceRegistry>::failure(allowed.error());
}
Result<void> Context::adoptOutput(ProviderHandle output, std::type_index type) const
{
    auto self = control_.lock();
    if (!self)
        return Result<void>::failure(makeError(ErrorCode::StaleContext, "instance expired"));
    auto allowed = self->business(epoch_);
    if (!allowed.hasValue())
        return allowed;
    if (!self->services || self->state != InstanceState::Loading)
        return Result<void>::failure(makeError(ErrorCode::InvalidArgument, "adoption requires managed activation"));
    auto valid = self->services->validateStaged(output, type, self->id);
    if (!valid.hasValue())
        return valid;
    const auto snapshot = output.snapshot().value();
    auto found =
        std::find_if(self->declarations.begin(), self->declarations.end(), [&](const ServiceOutput& declaration) {
            const auto resolved = realms_.resolve(declaration.key);
            return !(resolved < snapshot.key) && !(snapshot.key < resolved);
        });
    if (found == self->declarations.end() || found->type != type || found->metadata.minor != snapshot.metadata.minor) {
        auto error = makeError(ErrorCode::ProvisionIncomplete, "undeclared or mismatched native output");
        self->provisionError = error;
        return Result<void>::failure(error);
    }
    auto actual = snapshot.metadata.capabilities, expected = found->metadata.capabilities;
    std::sort(actual.begin(), actual.end());
    std::sort(expected.begin(), expected.end());
    if (actual != expected) {
        auto error = makeError(ErrorCode::ProvisionIncomplete, "native output capabilities differ from declaration");
        self->provisionError = error;
        return Result<void>::failure(error);
    }
    for (const auto& existing : self->outputs)
        if (existing.snapshot().value().id == snapshot.id)
            return Result<void>::failure(makeError(ErrorCode::InvalidArgument, "output already adopted"));
    self->outputs.push_back(std::move(output));
    self->outputs.back().markManaged();
    return Result<void>::success();
}
Result<std::vector<std::pair<ServiceKey, std::shared_ptr<detail::CommittedLease>>>>
Context::inputs(std::type_index type) const
{
    using Output = Result<std::vector<std::pair<ServiceKey, std::shared_ptr<detail::CommittedLease>>>>;
    auto self = control_.lock();
    if (!self)
        return Output::failure(makeError(ErrorCode::StaleContext, "instance expired"));
    auto allowed = self->business(epoch_);
    if (!allowed.hasValue())
        return Output::failure(allowed.error());
    std::vector<std::pair<ServiceKey, std::shared_ptr<detail::CommittedLease>>> result;
    for (const auto& lease : self->committed) {
        auto view = detail::committedSnapshot(lease, type);
        if (view.hasValue())
            result.emplace_back(view.value().key, lease);
        else if (view.error().code != ErrorCode::DependencyVersion)
            return Output::failure(view.error());
    }
    return Output::success(std::move(result));
}

/** @brief 消费托管索引，不允许无注册表实例假定存在默认服务。 */
Result<std::shared_ptr<detail::CommittedLease>> Context::consumeManaged(const ServiceKey& key, std::type_index type) const
{
    auto self = control_.lock();
    if (!self || !self->services) return Result<std::shared_ptr<detail::CommittedLease>>::failure(makeError(ErrorCode::StaleContext, "managed registry unavailable"));
    return consumeErased(*self->services, key, type);
}
/** @brief 固定本代服务租约，清理失败时保留账目而非提前释放提供者。 */
Result<std::shared_ptr<detail::CommittedLease>> Context::consumeErased(const ServiceRegistry& registry,
    const ServiceKey& key, std::type_index type) const
{
    using Output = Result<std::shared_ptr<detail::CommittedLease>>;
    auto control = control_.lock();
    if (!control) return Output::failure(makeError(ErrorCode::StaleContext, "instance context expired"));
    auto allowed = control->business(epoch_);
    if (!allowed.hasValue()) return Output::failure(allowed.error());
    return control->commit(registry, realms_.resolve(key), type);
}

detail::ConfigValue detail::readConfig(const std::weak_ptr<ConfigBinding>& source)
{
    auto binding = source.lock();
    if (!binding) return {};
    auto control = binding->instance.lock();
    if (!control || !control->business(binding->epoch).hasValue()) return {};
    return binding->value;
}

Result<std::weak_ptr<detail::ConfigBinding>>
Context::bindConfigErased(detail::ConfigValue initial, detail::ConfigPrepare prepare) const
{
    using Output = Result<std::weak_ptr<detail::ConfigBinding>>;
    const auto control = control_.lock();
    if (!control) return Output::failure(makeError(ErrorCode::StaleContext, "instance expired"));
    const auto allowed = control->business(epoch_);
    if (!allowed.hasValue()) return Output::failure(allowed.error());
    if (control->state != InstanceState::Loading || control->configBinding)
        return Output::failure(makeError(ErrorCode::ConfigConflict, "configuration can only be bound once during activation"));
    control->configBinding = std::make_shared<detail::ConfigBinding>(
        detail::ConfigBinding{control_, epoch_, std::move(initial), std::move(prepare)});
    return Output::success(control->configBinding);
}

Result<RunningConfig> Context::runningConfig() const
{
    const auto control = control_.lock();
    if (!control) return Result<RunningConfig>::failure(makeError(ErrorCode::StaleContext, "instance expired"));
    auto allowed = control->business(epoch_);
    if (!allowed.hasValue()) return Result<RunningConfig>::failure(allowed.error());
    if (control->state != InstanceState::Loading && control->state != InstanceState::Active)
        return Result<RunningConfig>::failure(makeError(ErrorCode::ContextClosing, "configuration is not active"));
    return Result<RunningConfig>::success({control->revision, control->config});
}

/** @brief 检查清理调用窗口和线程，不允许异步清理结束后复用旧能力。 */
Result<CleanupSnapshot> CleanupContext::snapshot() const
{
    auto access = access_.lock();
    if (!access || !access->valid.load()) return Result<CleanupSnapshot>::failure(makeError(ErrorCode::StaleContext, "cleanup access expired"));
    auto scheduler = access->scheduler.lock();
    if (!scheduler || !scheduler->isCurrentThread()) return Result<CleanupSnapshot>::failure(makeError(ErrorCode::WrongThread, "cleanup context requires owner thread"));
    return Result<CleanupSnapshot>::success(access->snapshot);
}

/** @brief 用 Effect 屏障登记清理；源任务真正完成即撤销清理访问窗口。 */
Result<EffectToken> Context::onCleanup(InstanceCleanup cleanup, std::string label) const
{
    if (!cleanup) return Result<EffectToken>::failure(makeError(ErrorCode::InvalidArgument, "empty instance cleanup"));
    auto control = control_.lock();
    if (!control) return Result<EffectToken>::failure(makeError(ErrorCode::StaleContext, "instance context expired"));
    if (!control->scheduler->isCurrentThread()) return Result<EffectToken>::failure(makeError(ErrorCode::WrongThread, "cleanup registration requires owner thread"));
    const CleanupSnapshot snapshot{control->id, control->runtime, epoch_, revision_, config_};
    std::weak_ptr<IScheduler> scheduler = control->scheduler;
    return effect([cleanup = std::move(cleanup), snapshot, scheduler](EffectSetupContext setup) {
        auto added = setup.addCleanup([cleanup, snapshot, scheduler] {
            auto access = std::make_shared<detail::CleanupAccess>();
            access->scheduler = scheduler;
            access->snapshot = snapshot;
            try {
                auto task = cleanup(CleanupContext(access));
                detail::TaskAccess::observe(task, [access](Task<void>::Snapshot) { access->valid.store(false); });
                return task;
            } catch (...) {
                access->valid.store(false);
                throw;
            }
        });
        return added.hasValue() ? completedTask() : failedTask(added.error());
    }, std::move(label));
}

bool Context::usesScheduler(const std::shared_ptr<IScheduler>& scheduler) const
{
    auto control = control_.lock();
    return control && control->scheduler == scheduler;
}
Result<void> Context::afterCleanup(CleanupFunction cleanup, std::string label) const
{
    if (!cleanup)
        return Result<void>::failure(makeError(ErrorCode::InvalidArgument, "empty finalizer"));
    auto control = control_.lock();
    if (!control)
        return Result<void>::failure(makeError(ErrorCode::StaleContext, "instance context expired"));
    auto allowed = control->business(epoch_);
    if (!allowed.hasValue())
        return allowed;
    if (!control->finalizers)
        control->finalizers.emplace(control->scheduler);
    auto accepted = control->finalizers->effect(
        [cleanup = std::move(cleanup)](EffectSetupContext setup) mutable {
            auto added = setup.addCleanup(std::move(cleanup));
            return added.hasValue() ? completedTask() : failedTask(added.error());
        },
        std::move(label));
    if (!accepted.hasValue())
        return Result<void>::failure(accepted.error());
    control->finalizerTokens.push_back(accepted.value());
    return Result<void>::success();
}

/** @brief 校验插件定义，保存可供多个实例共享的激活函数。 */
Runtime::Runtime(Activate activate, std::vector<ServiceRequirement> dependencies, std::vector<ServiceOutput> outputs)
{
    if (!activate) throw std::invalid_argument("empty plugin activation");
    std::set<ServiceKey> dependencyKeys, outputKeys;
    for (const auto& dependency : dependencies)
        if (!detail::validServiceDescriptor(dependency.key, dependency.type, dependency.capabilities) ||
            !dependencyKeys.insert(dependency.key).second)
            throw std::invalid_argument("invalid or duplicate service requirement");
    for (const auto& output : outputs)
        if (!detail::validServiceDescriptor(output.key, output.type, output.metadata.capabilities) ||
            !outputKeys.insert(output.key).second)
            throw std::invalid_argument("invalid or duplicate service output declaration");
    activate_ = std::make_shared<const Activate>(std::move(activate));
    id_ = detail::allocateId<RuntimeTag>();
    dependencies_ = std::move(dependencies);
    outputs_ = std::move(outputs);
}
Runtime Runtime::stateful(Activate activate, StateContract contract, std::vector<ServiceRequirement> dependencies,
                          std::vector<ServiceOutput> outputs)
{
    if (!detail::validStateSchema(contract.schema) || !contract.validate)
        throw std::invalid_argument("invalid state contract");
    auto runtime = Runtime(std::move(activate), std::move(dependencies), std::move(outputs));
    runtime.state_ = std::make_shared<const StateContract>(std::move(contract));
    return runtime;
}
std::optional<StateSchema> Runtime::stateSchema() const
{
    return state_ ? std::optional<StateSchema>(state_->schema) : std::nullopt;
}

/** @brief 在调用用户代码前建立实例与激活所有权。 */
Instance Instance::mount(const Runtime& runtime, std::shared_ptr<IScheduler> scheduler, std::string config,
                         std::shared_ptr<ServiceRegistry> services, RealmMap realms,
                         std::vector<ServiceRequirement> additionalDependencies, std::optional<StateSnapshot> state)
{
    if (services && !services->replacementMountAccess(runtime, realms, additionalDependencies).hasValue())
        throw std::invalid_argument("replacement scope reserves runtime or service key");
    auto instance = prepareMount({runtime, std::move(config), std::move(realms), std::move(additionalDependencies),
                                  {}, {}, std::move(state)}, std::move(scheduler), std::move(services));
    instance.startMount();
    return instance;
}
Instance Instance::prepareMount(detail::MountInput input, std::shared_ptr<IScheduler> scheduler,
                                std::shared_ptr<ServiceRegistry> services, std::shared_ptr<detail::InstanceControl> parent)
{
    auto& [runtime, config, realms, additionalDependencies, workload, owner, state, admission] = input;
    if (!runtime.activate_) throw std::invalid_argument("runtime handle moved from");
    if (state && (!runtime.state_ || !detail::checkStateSnapshot(*state).hasValue()))
        throw std::invalid_argument("state input requires a valid snapshot and stateful runtime");
    if (admission) {
        if (state || (admission->member.input &&
                      (!runtime.state_ || !detail::checkStateSnapshot(admission->member.input->value).hasValue())))
            throw std::invalid_argument("member state requires its actual stateful factory and immutable input");
        if (admission->member.parent) {
            const auto receipt = parent ? parent->stateReceipt.lock() : nullptr;
            if (!receipt || receipt->member.key != *admission->member.parent ||
                receipt->owner.lock() != admission->owner.lock() ||
                receipt->publication.lock() != admission->publication.lock() ||
                parent->stateReceiptEpoch != parent->epoch ||
                (receipt->member.input && (!parent->epochState || !parent->epochState->imported())))
                throw std::invalid_argument("member requires the actual imported parent epoch");
        } else if (parent)
            throw std::invalid_argument("root state member cannot be injected as a child");
    }
    if (services && !services->publicationAccess().hasValue())
        throw std::invalid_argument("publication group aborted");
    auto stateAllowed = detail::claimReplacementState(services ? services->publication_ : nullptr, admission);
    if (!stateAllowed.hasValue())
        throw std::invalid_argument(stateAllowed.error().message);
    auto control = std::make_shared<detail::InstanceControl>(std::move(scheduler), runtime.activate_);
    if (services && !services->usesScheduler(control->scheduler)) throw std::invalid_argument("managed registry requires same scheduler");
    for (const auto& entry : realms.overrides())
        if (!services || !services->containsRealm(entry.second)) throw std::invalid_argument("realm view contains foreign realm");
    std::set<ServiceKey> outputKeys;
    for (const auto& declaration : runtime.outputs_) {
        const auto key = realms.resolve(declaration.key);
        if (!services || !services->containsRealm(key.realm) || !outputKeys.insert(key).second)
            throw std::invalid_argument("invalid or duplicate resolved output realm/key");
    }
    auto dependencies = detail::mergeDependencies(runtime.dependencies_, additionalDependencies, realms);
    for (const auto& dependency : dependencies)
        if (services && !services->containsRealm(realms.resolve(dependency.key).realm)) throw std::invalid_argument("dependency uses foreign realm");
    control->config = std::move(config);
    control->hostOwner = std::move(owner);
    control->workload = workload;
    if (parent)
        control->origin = detail::InstanceControl::Parent(parent);
    control->runtime = runtime.id();
    control->stateContract = runtime.state_;
    control->stateReceipt = admission;
    if (admission)
        control->stateInput = admission->member.input;
    else if (state)
        control->stateInput = detail::ownStateSnapshot(std::move(*state)).value();
    control->dependencies = std::move(dependencies);
    control->additionalDependencies = std::move(additionalDependencies);
    control->declarations = runtime.outputs_;
    control->realms = std::move(realms);
    control->services = std::move(services);
    auto instance = Instance(control);
    if (control->services)
        detail::registerReplacementStageInstance(control->services->publication_, instance);
    control->pin = control;
    return instance;
}
void Instance::startMount() const
{
    const auto control = control_;
    detail::LifecycleTurn turn(control->journal());
    control->record(LifecycleKind::Mounted);
    if (control->services) {
        std::weak_ptr<detail::InstanceControl> weak = control;
        // 声明图可在 owner 线程直接请求排队。发布通知仍经调度器交付，激活只从队列进入。
        ScheduledJob activationJob{[weak] {
                                       if (auto self = weak.lock(); self && self->dirty && !self->stopping)
                                           self->enqueue(detail::InstanceControl::Trigger::Registry);
                                   },
                                   [weak] {
                                       if (auto self = weak.lock())
                                           self->notificationBlocked.store(true);
                                   }};
        control->subscription = std::make_shared<ScheduledJob>(std::move(activationJob));
        std::vector<ServiceKey> required, outputs, optionalOutputs;
        for (const auto& dependency : control->dependencies) required.push_back(control->realms.resolve(dependency.key));
        for (const auto& output : control->declarations)
            (output.required ? outputs : optionalOutputs).push_back(control->realms.resolve(output.key));
        control->services->declareInstance(
            control->id, std::move(required), std::move(outputs), std::move(optionalOutputs),
            [weak] {
                auto self = weak.lock();
                if (!self || self->state != InstanceState::Active || self->deliveryBlocked())
                    return Result<void>::failure(
                        makeError(ErrorCode::ContextClosing, "publication member is not active"));
                auto allowed = self->business(self->epoch);
                if (!allowed.hasValue())
                    return allowed;
                const auto snapshot = Instance(self).snapshot();
                if (!snapshot.hasValue() || snapshot.value().deliveryBlocked ||
                    snapshot.value().resources.deliveryBlocked)
                    return Result<void>::failure(
                        makeError(ErrorCode::SchedulerClosed, "member resource delivery blocked"));
                return Result<void>::success();
            },
            [weak] {
                if (auto self = weak.lock())
                    self->stop();
            },
            control->subscription);
    }
    if (!control->stopping)
        control->enqueue();
}

/** @brief 读取共享的激活任务。 */
Task<void> Instance::ready() const { return control_->ready.task(); }

/** @brief owner 线程请求停止，跨线程不修改实例状态。 */
Task<CleanupReport> Instance::stop() const
{
    if (!control_)
        return detail::queryFailure<CleanupReport>(ErrorCode::InvalidArgument, "instance moved from");
    if (!control_->scheduler->isCurrentThread()) {
        Promise<CleanupReport> failed;
        failed.reject(makeError(ErrorCode::WrongThread, "instance stop requires owner thread"));
        return failed.task();
    }
    if (!control_->stopping) {
        auto allowed = control_->mutationAccess();
        if (!allowed.hasValue()) {
            Promise<CleanupReport> failed;
            failed.reject(allowed.error());
            return failed.task();
        }
    }
    return control_->stop();
}

/** @brief 汇总实例和 EffectScope 状态。 */
Result<InstanceSnapshot> Instance::snapshot() const
{
    auto resources = control_->scope.snapshot();
    if (!resources.hasValue()) return Result<InstanceSnapshot>::failure(resources.error());
    std::optional<ScopeSnapshot> finalizers;
    if (control_->finalizers) {
        auto value = control_->finalizers->snapshot();
        if (!value.hasValue())
            return Result<InstanceSnapshot>::failure(value.error());
        finalizers = value.value();
    }
    const auto* owner = std::get_if<detail::InstanceControl::Parent>(&control_->origin);
    const auto parent = owner ? owner->lock() : nullptr;
    return Result<InstanceSnapshot>::success(
        {control_->state, control_->deliveryBlocked() || (finalizers && finalizers->deliveryBlocked), resources.value(),
         control_->epoch, control_->revision, control_->id, control_->runtime, control_->committed.size(),
         control_->failure, control_->children.size(), std::move(finalizers), control_->finalizing,
         parent ? parent->id : InstanceId{}, control_->workload, control_->stopping,
         control_->state != InstanceState::Disposed && control_->quarantined()});
}

/** @brief 复用激活预检的精确查找，诊断不调用服务或改变 committed 保留。 */
Result<std::vector<DependencySnapshot>> Instance::dependencies() const
{
    if (!control_->scheduler->isCurrentThread())
        return Result<std::vector<DependencySnapshot>>::failure(makeError(ErrorCode::WrongThread, "dependency snapshot requires owner thread"));
    std::vector<DependencySnapshot> result;
    for (const auto& dependency : control_->dependencies) {
        DependencySnapshot item{control_->realms.resolve(dependency.key), dependency.minimumMinor, dependency.capabilities, {}};
        if (!control_->services) item.error = makeError(ErrorCode::DependencyMissing, "instance has no managed registry");
        else {
            auto found = control_->services->findErased(item.key, dependency.type, dependency.minimumMinor, dependency.capabilities);
            if (!found.hasValue()) item.error = found.error();
        }
        result.push_back(std::move(item));
    }
    return Result<std::vector<DependencySnapshot>>::success(std::move(result));
}

/** @brief 固定和附加需求已按解析后的键合并排序；提交路径已按注册表、键和类型复用租约。 */
Result<std::vector<DynamicDependencySnapshot>> Instance::dynamicDependencies() const
{
    using Output = Result<std::vector<DynamicDependencySnapshot>>;
    if (!control_->scheduler->isCurrentThread())
        return Output::failure(makeError(ErrorCode::WrongThread, "dependency snapshot requires owner thread"));
    const auto& declared = control_->dependencies;
    std::vector<DynamicDependencySnapshot> result;
    for (const auto& lease : control_->committed) {
        if (!lease->active) continue;
        const auto& binding = *lease->binding;
        const auto match = std::lower_bound(declared.begin(), declared.end(), binding.key,
            [](const ServiceRequirement& requirement, const ServiceKey& key) { return requirement.key < key; });
        if (control_->services && match != declared.end() &&
            detail::matchesCommitted(lease, match->key, match->type, control_->services->control_))
            continue;
        result.push_back({lease->instance, lease->epoch, binding.id, binding.key, static_cast<bool>(lease->invalidated)});
    }
    return Output::success(std::move(result));
}

/** @brief 检查弱上下文后登记业务资源。 */
Result<EffectToken> Context::effect(EffectSetup setup, std::string label) const
{
    auto control = control_.lock();
    if (!control) return Result<EffectToken>::failure(makeError(ErrorCode::StaleContext, "instance context expired"));
    if (!control->scheduler->isCurrentThread()) return Result<EffectToken>::failure(makeError(ErrorCode::WrongThread, "context requires owner thread"));
    if (!detail::replacementAllowsBusiness(control->replacement,
                                           control->services ? control->services->publication_ : nullptr))
        return Result<EffectToken>::failure(makeError(ErrorCode::ContextClosing, "replacement business frozen"));
    if (control->services) {
        auto access = control->services->publicationAccess();
        if (!access.hasValue())
            return Result<EffectToken>::failure(access.error());
    }
    if (control->stopping) return Result<EffectToken>::failure(makeError(ErrorCode::ContextClosing, "instance stopping"));
    if (epoch_ != control->epoch) return Result<EffectToken>::failure(makeError(ErrorCode::StaleContext, "old activation epoch"));
    if (control->retiring || control->dirty) return Result<EffectToken>::failure(makeError(ErrorCode::ContextClosing, "activation retiring"));
    return control->scope.effect(std::move(setup), std::move(label));
}

/** @brief 接受配置命令，旧操作立即被覆盖，但旧资源仍由屏障持有。 */
Result<OperationHandle> Instance::change(std::string config, ConfigRevision expectedRevision, bool revise) const
{
    auto& c = *control_;
    auto allowed = c.changeAccess(expectedRevision, revise);
    if (!allowed.hasValue()) return Result<OperationHandle>::failure(allowed.error());
    c.newOperation();
    if (revise) ++c.revision;
    c.config = std::move(config);
    c.dirty = true;
    if (c.epoch == 0) c.enqueue();
    else if (c.state == InstanceState::Failed && !c.retiring) {
        c.scope = EffectScope(c.scheduler);
        c.enqueue();
    } else c.retire();
    return Result<OperationHandle>::success({c.revision, c.target.task(), c.operationId, c.id});
}

/** @brief 接受新配置并递增配置修订。 */
Result<OperationHandle> Instance::update(std::string config, ConfigRevision expectedRevision) const
{ return change(std::move(config), expectedRevision, true); }

Result<bool> Instance::supportsInPlace() const
{
    const auto allowed = checkMutation();
    if (!allowed.hasValue()) return Result<bool>::failure(allowed.error());
    return Result<bool>::success(control_->configurable());
}

Result<OperationHandle> Instance::updateInPlace(std::string config, ConfigRevision expectedRevision) const
{
    return applyInPlace(std::move(config), expectedRevision, {}, nullptr);
}

Result<OperationHandle> detail::InstanceOwnershipAccess::updateInPlace(
    const Instance& instance, const std::shared_ptr<const InstanceOwnerIdentity>& owner, std::string config,
    ConfigRevision expected, std::string& recorded)
{
    if (!owner) return Result<OperationHandle>::failure(makeError(ErrorCode::InvalidArgument, "missing configuration owner"));
    return instance.applyInPlace(std::move(config), expected, owner, &recorded);
}

Result<OperationHandle> Instance::applyInPlace(std::string config, ConfigRevision expectedRevision,
    const std::shared_ptr<const detail::InstanceOwnerIdentity>& owner, std::string* recorded) const
{
    using Output = Result<OperationHandle>;
    const auto control = control_;
    if (!control) return Output::failure(makeError(ErrorCode::InvalidArgument, "instance moved from"));
    auto& c = *control;
    const auto check = [&]() -> Result<void> {
        auto allowed = c.changeAccess(expectedRevision, true);
        if (!allowed.hasValue()) return allowed;
        if (owner != c.hostOwner || (recorded && *recorded != c.config) || !c.configurable())
            return Result<void>::failure(makeError(ErrorCode::ConfigConflict, "instance cannot apply configuration in place"));
        return Result<void>::success();
    };
    auto allowed = check();
    if (!allowed.hasValue()) return Output::failure(allowed.error());
    if (config == c.config) return operation();

    const auto captured = c.epoch;
    detail::LifecycleTurn turn(c.journal());
    const auto previousOperation = c.operationId;
    const auto binding = c.configBinding;
    const auto previous = c.config;
    binding->claimed = false;
    auto candidate = c.guardedCall([&] {
        return binding->prepare(binding->value.get(), previous, config);
    }, "instance.config.prepare");
    if (!candidate.hasValue()) return Output::failure(candidate.error());

    auto value = std::move(candidate).value();
    // 未发布的回执没有观察者。分配、完成及准备驱动记录全部发生在最后一次复核前。
    const auto next = detail::nextOperationId();
    const auto revision = expectedRevision + 1;
    Promise<StableReport> target;
    target.resolve(StableReport{StableOutcome::Active, revision, captured});
    auto receipt = Output::success({revision, target.task(), next, c.id});
    std::string mirror = recorded ? config : std::string{};
    auto confirmed = check();
    if (!confirmed.hasValue()) return Output::failure(confirmed.error());
    if (c.epoch != captured || c.operationId != previousOperation || c.configBinding != binding || binding->claimed)
        return Output::failure(makeError(ErrorCode::ConfigConflict, "configuration source changed during preparation"));

    // 只有无失败的值切换。旧值与旧 Promise 在离开此区后才释放。
    static_assert(std::is_nothrow_swappable_v<Promise<StableReport>>);
    [&]() noexcept {
        binding->value.swap(value);
        c.config.swap(config);
        if (recorded) recorded->swap(mirror);
        c.revision = revision;
        c.operationId = next;
        std::swap(c.target, target);
    }();
    c.record(LifecycleKind::ConfigApplied);
    return receipt;
}

Result<void> Instance::checkMutation() const
{
    if (!control_)
        return Result<void>::failure(makeError(ErrorCode::InvalidArgument, "instance moved from"));
    if (!control_->scheduler->isCurrentThread())
        return Result<void>::failure(makeError(ErrorCode::WrongThread, "mutation check requires owner thread"));
    if (!control_->scheduler->isOpen())
        return Result<void>::failure(makeError(ErrorCode::SchedulerClosed, "scheduler closed"));
    return control_->mutationAccess();
}
void Instance::setReplacement(const std::shared_ptr<detail::ReplacementScopeControl>& claim) const
{
    control_->replacement = claim;
    // 同步回调内即使已解除换版占用，也不能再发布占用前准备的值。
    if (control_->configBinding) control_->configBinding->claimed = true;
}
void Instance::clearReplacement(const std::shared_ptr<detail::ReplacementScopeControl>& claim) const
{
    if (control_->replacement.lock() == claim)
        control_->replacement.reset();
}
void Instance::resumeReplacement() const
{
    const auto control = control_;
    if (!control->stopping &&
        detail::replacementAllowsActivation(control->replacement,
                                            control->services ? control->services->publication_ : nullptr)) {
        if (control->state == InstanceState::Active && control->business(control->epoch).hasValue()) {
            const auto waiting = control->activeContexts;
            control->publishContext(Context(control, control->epoch, control->revision, control->config, control->realms), control->epoch,
                                    waiting);
        }
        if (control->dirty)
            control->enqueue();
    }
}
bool Instance::preparedForPublication() const noexcept
{
    const auto& control = control_;
    return control && control->state == InstanceState::Active && !control->quarantined() && !control->stopping &&
           !control->retiring && !control->dirty;
}
ReplacementInput Instance::captureReplacementInput(InstanceId parent) const
{
    const auto& control = control_;
    return {control->id,           parent,
            control->runtime,      {},
            control->config,       control->realms,
            control->dependencies, control->additionalDependencies,
            control->epoch,        control->revision,
            control->declarations, control->workload};
}
Task<CleanupReport> Instance::stopForReplacement(const std::shared_ptr<detail::ReplacementScopeControl>& claim) const
{
    if (!control_->scheduler->isCurrentThread() || control_->replacement.lock() != claim)
        return detail::queryFailure<CleanupReport>(ErrorCode::InvalidArgument, "foreign replacement stop");
    if (!claim->selection.subscriptions) return control_->stop();
    const auto barrier = claim->selection.subscriptions->barriers.find(control_->id);
    if (barrier == claim->selection.subscriptions->barriers.end()) return control_->stop();
    // 缺少其他依赖的连接尚未取得资源。保留原先的等待，释放预约后才重新排队。
    if (control_->state == InstanceState::Pending && control_->dirty && !control_->stopping &&
        !control_->retiring && control_->committed.empty() && control_->outputs.empty()) {
        barrier->second.resolve(CleanupReport{true, {}});
        return barrier->second.task();
    }
    if (control_->stopping || control_->retiring || control_->dirty || control_->callbackActive ||
        control_->state != InstanceState::Active)
        return detail::queryFailure<CleanupReport>(ErrorCode::ContextClosing, "subscription changed before retirement");
    auto done = barrier->second.task();
    control_->invalidate();
    return done;
}

bool detail::KernelControl::subscriptionLeaf(const Instance& instance, const KernelOwnership& owned) const
{
    const auto& state = *instance.control_;
    if (state.dependencies.empty() || !state.children.empty() || state.stateContract || state.configBinding ||
        state.stopping || state.retiring || state.callbackActive || state.failed || state.retirementFailure ||
        std::any_of(state.declarations.begin(), state.declarations.end(),
                    [](const auto& output) { return !output.required; }))
        return false;
    if (state.state == InstanceState::Pending)
        return state.dirty && state.committed.empty() && state.outputs.empty();
    if (state.state != InstanceState::Active || state.dirty || state.dependencies.size() != state.committed.size() ||
        state.declarations.size() != state.outputs.size())
        return false;
    // 激活前按已解析的声明顺序取租约。后续临时借用、可选输出和外部注册表都不能自动重放。
    for (std::size_t index = 0; index != state.dependencies.size(); ++index) {
        const auto& lease = state.committed[index];
        const auto& required = state.dependencies[index];
        if (!lease->managed || !lease->binding->managedProvider || lease->epoch != state.epoch ||
            lease->binding->state != BindingState::Published ||
            !matchesCommitted(lease, state.realms.resolve(required.key), required.type, services_->control_))
            return false;
        const auto source = owned.find(lease->binding->provider);
        if (source == owned.end()) return false;
        const auto& provider = *source->second.instance.control_;
        const auto supplied = [&](const auto& output) {
            return output.required &&
                   matchesCommitted(lease, provider.realms.resolve(output.key), output.type, services_->control_);
        };
        if (std::none_of(provider.declarations.begin(), provider.declarations.end(), supplied)) return false;
    }
    return true;
}

Task<CleanupReport> Instance::stopForShutdown() const
{
    return control_->stop();
}

/** @brief 激活前登记根来源和任务身份。重复挂载由新 InstanceId 区分。 */
void detail::KernelControl::registerRoot(const Instance& instance)
{
    const auto& state = instance.control_;
    instances_.emplace(state->id, instance);
    state->origin = weak_from_this();
}

/** @brief 先枚举根，按父代注入顺序逐层展开。只读真实在册对象，不递归或获取服务。 */
std::vector<Instance> detail::KernelControl::members(KernelView view) const
{
    std::vector<Instance> result;
    result.reserve(instances_.size());
    for (const auto& root : instances_)
        result.push_back(root.second);
    if (view == KernelView::Tree)
        InstanceOwnershipAccess::expand(result);
    return result;
}

void detail::InstanceOwnershipAccess::expand(std::vector<Instance>& roots)
{
    for (std::size_t i = 0; i < roots.size(); ++i)
        for (const auto& child : roots[i].control_->children)
            roots.push_back(Instance(child));
}

void detail::RuntimeUsage::observe(const InstanceControl& state, WorkloadId workload)
{
    ++count;
    if (!fault.valid() && state.workload == workload && state.quarantined())
        fault = state.id;
}

detail::InstanceOwnershipAccess::Capacity::Capacity(const Kernel& kernel) : limits_(kernel.control_->limits_)
{
    const auto live = kernel.control_->members(KernelView::Tree);
    total_ = live.size();
    for (const auto& instance : live)
        usage_[instance.control_->runtime].observe(*instance.control_, {});
}

bool detail::InstanceOwnershipAccess::Capacity::released(const Instance& instance) const
{
    return released_.count(instance.control_->id) != 0;
}

void detail::InstanceOwnershipAccess::Capacity::retire(const Instance& instance, bool keepRoot)
{
    if (instance.control_->state == InstanceState::Disposed || released(instance))
        return;
    std::vector<Instance> subtree{instance};
    expand(subtree);
    for (std::size_t i = keepRoot ? 1 : 0; i < subtree.size(); ++i) {
        const auto& state = *subtree[i].control_;
        if (released_.insert(state.id).second) {
            --usage_.at(state.runtime).count;
            --total_;
        }
    }
}

Result<void> detail::InstanceOwnershipAccess::Capacity::add(RuntimeId runtime, std::size_t depth)
{
    auto& used = usage_[runtime];
    auto allowed = used.check(limits_, total_, depth);
    if (allowed.hasValue()) {
        ++used.count;
        ++total_;
    }
    return allowed;
}

/** @brief 预检不触发插件，不从配置或全局错误推断任务是否受影响。 */
Result<void> detail::KernelControl::admit(RuntimeId runtime, WorkloadId workload, std::size_t depth) const
{
    const auto live = members(KernelView::Tree);
    RuntimeUsage usage;
    for (const auto& instance : live)
        if (instance.control_->runtime == runtime)
            usage.observe(*instance.control_, workload);
    return usage.check(limits_, live.size(), depth);
}

/** @brief 仅使用真实根的终态输入，重挂与首次挂载复用同一准入及登记路径。 */
Result<Instance> detail::KernelControl::remount(const Instance& previous)
{
    using Output = Result<Instance>;
    if (!scheduler_->isCurrentThread())
        return Output::failure(makeError(ErrorCode::WrongThread, "remount requires owner thread"));
    const auto& state = previous.control_;
    const auto* source = state ? std::get_if<InstanceControl::Root>(&state->origin) : nullptr;
    if (!source || source->lock().get() != this)
        return Output::failure(makeError(ErrorCode::InvalidArgument, "remount needs a root of this kernel"));
    if (state->state != InstanceState::Disposed || state->deliveryBlocked())
        return Output::failure(makeError(ErrorCode::ContextClosing, "remount requires a quiescent disposed instance"));
    auto mutableAccess = previous.checkMutation();
    if (!mutableAccess.hasValue())
        return Output::failure(mutableAccess.error());
    for (const auto& entry : runtimes_)
        if (entry.second.id() == state->runtime)
            return mountRoot({entry.second, state->config, state->realms, state->additionalDependencies,
                              state->workload, state->hostOwner});
    return Output::failure(makeError(ErrorCode::InvalidArgument, "runtime no longer registered"));
}

Result<std::shared_ptr<const detail::InstanceOwnerIdentity>>
detail::InstanceOwnershipAccess::owner(const Instance& instance)
{
    using Output = Result<std::shared_ptr<const InstanceOwnerIdentity>>;
    const auto control = instance.control_;
    if (!control)
        return Output::failure(makeError(ErrorCode::InvalidArgument, "ownership source was moved from"));
    if (!control->scheduler->isCurrentThread())
        return Output::failure(makeError(ErrorCode::WrongThread, "ownership query requires owner thread"));
    return Output::success(control->hostOwner);
}
/** @brief 驱动广播停止后不再等候激活通知，仍须检查主资源和末尾清理的真实投递状态。 */
Result<bool> detail::InstanceOwnershipAccess::deliveryBlocked(const Instance& instance, bool closing)
{
    const auto snapshot = instance.snapshot();
    if (!snapshot.hasValue())
        return Result<bool>::failure(snapshot.error());
    const auto& state = snapshot.value();
    if (state.state == InstanceState::Disposed)
        return Result<bool>::success(false);
    const auto& control = *instance.control_;
    if (closing && control.stopping)
        return Result<bool>::success(control.lifecycleBlocked.load() || state.resources.deliveryBlocked ||
                                     (state.finalizers && state.finalizers->deliveryBlocked));
    return Result<bool>::success(state.deliveryBlocked || state.resources.deliveryBlocked);
}
bool detail::ReplacementScopeControl::observersReady() const noexcept
{
    if (!selection.subscriptions) return true;
    for (const auto& child : selection.subscriptions->observers) {
        const auto found = staged.find(child.second.rebound);
        if (found == staged.end()) return false;
        const auto& control = *found->second.control_;
        if (control.replacement.lock().get() != this || control.state != InstanceState::Pending ||
            control.quarantined() || control.stopping || control.retiring || !control.children.empty() ||
            !control.committed.empty() || !control.outputs.empty())
            return false;
    }
    return true;
}
Result<detail::PreparedInstanceOwnership>
detail::InstanceOwnershipAccess::prepare(const Instance& instance, std::shared_ptr<const InstanceOwnerIdentity> owner)
{
    using Output = Result<PreparedInstanceOwnership>;
    if (!owner || owner->thread != std::this_thread::get_id())
        return Output::failure(makeError(ErrorCode::WrongThread, "ownership preparation requires owner thread"));
    std::vector<PreparedInstanceOwnership::Member> members;
    std::vector<Instance> pending{instance};
    while (!pending.empty()) {
        auto member = std::move(pending.back());
        pending.pop_back();
        auto previous = InstanceOwnershipAccess::owner(member);
        if (!previous.hasValue())
            return Output::failure(previous.error());
        if (previous.value() && previous.value() != owner)
            return Output::failure(makeError(ErrorCode::ConfigConflict, "instance belongs to another host owner"));
        const auto claim = member.control_->replacement.lock();
        // 观察者在提交后才可订阅。只能随同一预约下的已准备根接管，不能作为独立入口。
        const auto deferred = [&] {
            if (members.empty() || !claim->selection.subscriptions || claim != instance.control_->replacement.lock())
                return false;
            const auto& observers = claim->selection.subscriptions->observers;
            return std::any_of(observers.begin(), observers.end(), [&](const auto& entry) {
                return entry.second.rebound == member.control_->id;
            }) && claim->observersReady();
        };
        if (!claim || claim->state != ReplacementScopeState::Prepared ||
            (!member.preparedForPublication() && !deferred()))
            return Output::failure(
                makeError(ErrorCode::ConfigConflict, "ownership adoption requires prepared candidate"));
        for (const auto& child : member.control_->children)
            pending.push_back(Instance(child));
        members.push_back({std::move(member), std::move(previous).value()});
    }
    return Output::success(PreparedInstanceOwnership(std::move(owner), std::move(members)));
}
bool detail::PreparedInstanceOwnership::ready() const noexcept
{
    if (!owner_ || owner_->thread != std::this_thread::get_id() || published_)
        return false;
    for (const auto& member : members_)
        if (member.instance.control_->hostOwner != member.previous)
            return false;
    return true;
}
void detail::PreparedInstanceOwnership::publish() noexcept
{
    if (published_)
        return;
    for (const auto& member : members_)
        member.instance.control_->hostOwner = owner_;
    published_ = true;
}

/** @brief 仅在失败回滚完成后重试，不允许绕过清理失败。 */
Result<OperationHandle> Instance::retry() const
{
    if (!control_->scheduler->isCurrentThread()) return Result<OperationHandle>::failure(makeError(ErrorCode::WrongThread, "retry requires owner thread"));
    auto admitted = detail::replacementMutationAccess(control_->replacement);
    if (!admitted.hasValue())
        return Result<OperationHandle>::failure(admitted.error());
    if (control_->stopping) return Result<OperationHandle>::failure(makeError(ErrorCode::InstanceDisposed, "instance terminated"));
    if (!control_->failed || control_->retiring || control_->state != InstanceState::Failed)
        return Result<OperationHandle>::failure(makeError(ErrorCode::InvalidArgument, "retry requires quiescent failure"));
    return change(control_->config, control_->revision, false);
}

/** @brief 获取当前操作的所属实例和真实观察任务。 */
Result<OperationHandle> Instance::operation() const
{
    if (!control_->scheduler->isCurrentThread()) return Result<OperationHandle>::failure(makeError(ErrorCode::WrongThread, "operation requires owner thread"));
    return Result<OperationHandle>::success({control_->revision, control_->target.task(), control_->operationId, control_->id});
}

/** @brief 只读回执只需核对来源，无需在实例中查询历史。 */
Task<StableReport> Instance::awaitTarget(const OperationHandle& operation) const
{
    if (!control_->scheduler->isCurrentThread()) return detail::queryFailure<StableReport>(ErrorCode::WrongThread, "awaitTarget requires owner thread");
    if (operation.instance != control_->id)
        return detail::queryFailure<StableReport>(ErrorCode::InvalidArgument, "foreign operation");
    return operation.target;
}

/** @brief 只观察当前有效或后续新代次，不保存历史上下文或赋予跨代能力。 */
Task<Context> Instance::whenActiveAfter(Epoch afterEpoch) const
{
    if (!control_)
        return detail::queryFailure<Context>(ErrorCode::InvalidArgument, "activation source was moved from");
    auto& control = *control_;
    if (!control.scheduler->isCurrentThread())
        return detail::queryFailure<Context>(ErrorCode::WrongThread, "activation context requires owner thread");
    if (control.stopping)
        return detail::queryFailure<Context>(ErrorCode::InstanceDisposed, "instance has stopped accepting activations");
    if (afterEpoch > control.epoch)
        return detail::queryFailure<Context>(ErrorCode::InvalidArgument, "activation threshold exceeds current epoch");
    if (!control.scheduler->isOpen() || control.deliveryBlocked())
        return detail::queryFailure<Context>(ErrorCode::SchedulerClosed, "activation context delivery unavailable");
    auto resources = control.scope.snapshot();
    if (!resources.hasValue()) {
        Promise<Context> failed;
        failed.reject(resources.error());
        return failed.task();
    }
    if (resources.value().deliveryBlocked)
        return detail::queryFailure<Context>(ErrorCode::SchedulerClosed, "activation scope delivery unavailable");
    Promise<Context> result;
    if (control.state == InstanceState::Active && control.epoch > afterEpoch &&
        control.business(control.epoch).hasValue())
        result.resolve(Context(control_, control.epoch, control.revision, control.config, control.realms));
    else
        control.activeContexts.push_back({afterEpoch, result});
    return result.task();
}

/** @brief 新代次启动时替换实例持有的 Promise，既有 Task 仍观察原代次。 */
Task<ActiveReport> Instance::awaitActive(Epoch epoch) const
{
    if (!control_->scheduler->isCurrentThread()) return detail::queryFailure<ActiveReport>(ErrorCode::WrongThread, "awaitActive requires owner thread");
    if (!control_->active || control_->epoch != epoch)
        return detail::queryFailure<ActiveReport>(ErrorCode::InvalidArgument, "not the latest started epoch");
    return control_->active->task();
}
} // namespace plugin_runtime
