/** @file diagnostics.cpp
 * @brief 按内核序号对账，将操作与实例关联到只含白名单字段的日志。
 */
#include "diagnostics.hpp"
#include <plugin_runtime/replacement_operation.hpp>
#include <deque>
#include <stdexcept>
#include <utility>

namespace plugin_runtime::host {
namespace {
/** @brief 枚举只允许转换为内置词，无效值不会索引越界。 */
template<class Enum, std::size_t N> const char* label(Enum value, const char* const (&names)[N])
{
    const auto index = static_cast<std::size_t>(value);
    return index < N ? names[index] : "unknown";
}
constexpr const char* events[] = {
    "Mounted", "Waiting", "Activating", "Activated", "Failed", "Retiring", "CleanupFailed", "Disposed",
    "BindingStaged", "BindingHeld", "BindingPublished", "BindingRetiring", "BindingReleased",
    "LeaseAcquired", "LeaseReleased", "RolledBack", "ConfigApplied"
};
constexpr const char* actions[] = {
    "Configuration", "Installation", "Replacement", "Recovery", "Uninstall", "Enable", "Disable", "Recreate"
};
constexpr const char* states[] = {"Pending", "Loading", "Active", "Unloading", "Failed", "Disposed"};

/** @brief 保留故障类别，绝不写出用户提供的错误详情、路径和嵌套原因。 */
std::string errorLabel(std::optional<ErrorCode> error)
{
    if (!error) return "none";
    switch (*error) {
    case ErrorCode::DependencyMissing: return "DependencyMissing";
    case ErrorCode::DependencyVersion: return "DependencyVersion";
    case ErrorCode::DependencyCycle: return "DependencyCycle";
    case ErrorCode::ActivationFailed: return "ActivationFailed";
    case ErrorCode::CleanupFailed: return "CleanupFailed";
    case ErrorCode::CleanupTimeout: return "CleanupTimeout";
    case ErrorCode::RecoveryFailed: return "RecoveryFailed";
    case ErrorCode::CallbackFailed: return "CallbackFailed";
    default: return std::to_string(static_cast<int>(*error));
    }
}
} // namespace

/** @brief owner 线程串行处理；只缓存输出值，重挂没有执行插件的入口。 */
struct RuntimeDiagnostics::State {
    std::shared_ptr<Kernel> kernel;
    std::function<void(const DiagnosticRecord&)> sink;
    std::deque<DiagnosticRecord> pending;
    std::uint64_t cursor = 0;
    std::uint64_t dropped = 0;
    bool writing = false;
    bool closed = false;

    /** @brief 防止输出接收方在写入栈内递归产生诊断。 */
    void write(DiagnosticRecord record)
    {
        if (writing || closed) return;
        if (!sink) {
            if (pending.size() == lifecycleCapacity) {
                pending.pop_front();
                ++dropped;
            }
            pending.push_back(std::move(record));
            return;
        }
        writing = true;
        try {
            auto callback = sink;
            callback(record);
        } catch (...) {
            ++dropped;
            sink = {};
        }
        writing = false;
    }

    /** @brief 以实时实例树为准，包含等待、清理失败和资源保留。 */
    Result<LifecycleSnapshot> snapshot()
    {
        auto current = kernel->lifecycleSnapshot();
        if (!current.hasValue() || writing || closed) return current;
        const auto& view = current.value();
        cursor = view.cursor;
        if (!sink) return current;
        write({{}, {}, "runtime snapshot cursor=" + std::to_string(cursor) +
                       " instances=" + std::to_string(view.instances.size()) +
                       " bindings=" + std::to_string(view.bindings.size()) +
                       " lostThrough=" + std::to_string(view.lostThrough)});
        for (const auto& item : view.instances) {
            if (!sink) break;
            write({item.operation, item.error, std::string("runtime state=") + label(item.state, states) +
                   " instance=" + std::to_string(item.instance.value()) + " parent=" + std::to_string(item.parent.value()) +
                   " epoch=" + std::to_string(item.epoch) + " operation=" + std::to_string(item.operation.value()) +
                   " revision=" + std::to_string(item.revision) + " leases=" + std::to_string(item.committedLeases) +
                   " quarantined=" + std::to_string(item.quarantined) + " blocked=" + std::to_string(item.deliveryBlocked) +
                   " error=" + errorLabel(item.error)});
        }
        return current;
    }

    /** @brief 已缺失的前缀转为显式缺口和快照，不猜测中间事件。 */
    void observe(const LifecycleBatch& batch)
    {
        for (const auto& event : batch.events) {
            if (event.sequence <= cursor) continue;
            if (batch.lostThrough > cursor || event.sequence != cursor + 1) {
                write({{}, {}, "runtime gap cursor=" + std::to_string(cursor) +
                               " lostThrough=" + std::to_string(batch.lostThrough)});
                snapshot();
                return;
            }
            cursor = event.sequence;
            write({event.operation, event.error, std::string("runtime event=") + label(event.kind, events) +
                   " seq=" + std::to_string(event.sequence) + " instance=" + std::to_string(event.instance.value()) +
                   " epoch=" + std::to_string(event.epoch) + " operation=" + std::to_string(event.operation.value()) +
                   " binding=" + std::to_string(event.binding.value()) + " error=" + errorLabel(event.error)});
        }
    }
};

RuntimeDiagnostics::RuntimeDiagnostics(std::shared_ptr<Kernel> kernel, std::shared_ptr<IScheduler> scheduler)
    : state_(std::make_shared<State>()), scope_(scheduler)
{
    if (!kernel || !kernel->usesScheduler(scheduler))
        throw std::invalid_argument("diagnostics requires the kernel scheduler");
    state_->kernel = std::move(kernel);
    std::weak_ptr<State> weak = state_;
    state_->kernel->observeLifecycle(scope_, [weak](const LifecycleBatch& batch) {
        if (auto state = weak.lock()) state->observe(batch);
    }).value();
    state_->snapshot();
}

void RuntimeDiagnostics::setSink(std::function<void(const DiagnosticRecord&)> sink)
{
    auto& state = *state_;
    if (state.writing || state.closed) return;
    state.sink = std::move(sink);
    if (!state.sink) return;
    if (state.dropped) {
        const auto count = std::exchange(state.dropped, 0);
        state.write({{}, {}, "runtime dropped=" + std::to_string(count)});
        if (!state.sink) state.dropped += count;
    }
    while (state.sink && !state.pending.empty()) {
        auto record = std::move(state.pending.front());
        state.pending.pop_front();
        state.write(std::move(record));
    }
    state.snapshot();
}

void RuntimeDiagnostics::receipt(DiagnosticAction action, OperationId operation, OperationId related,
                                 ConfigRevision revision, std::optional<ErrorCode> error, InstanceId instance, bool retained) noexcept
{
    try {
        state_->write({operation, error, std::string("runtime receipt=") + label(action, actions) +
                       " operation=" + std::to_string(operation.value()) + " related=" + std::to_string(related.value()) +
                       " revision=" + std::to_string(revision) + " instance=" + std::to_string(instance.value()) +
                       " error=" + errorLabel(error) + (retained ? " retained=1" : "")});
    } catch (...) {
        ++state_->dropped;
    }
}

void RuntimeDiagnostics::replacement(const ReplacementReport& report, OperationId related) noexcept
{
    // 提交后仍可能因释放预约或配置通知失败而保留资源。优先保留原始失败分类。
    std::optional<ErrorCode> cause;
    if (!report.errors.empty()) cause = report.errors.front().code;
    else if (report.outcome == ReplacementOutcome::Cancelled) cause = ErrorCode::OperationCancelled;
    else if (report.outcome != ReplacementOutcome::Applied) cause = ErrorCode::RecoveryFailed;
    if (report.instances.empty()) {
        const auto instance = report.errors.empty() ? InstanceId{}
            : report.errors.front().instance.value_or(InstanceId{});
        receipt(DiagnosticAction::Replacement, report.operation, related, 0, cause, instance, report.resourcesRetained);
    }
    for (const auto& mapping : report.instances) {
        receipt(DiagnosticAction::Replacement, report.operation, related, 0, cause,
                report.committed ? mapping.current : mapping.previous, report.resourcesRetained);
        if (report.recovered) {
            std::optional<ErrorCode> recovery;
            if (report.outcome == ReplacementOutcome::Failed)
                recovery = report.errors.empty() ? ErrorCode::RecoveryFailed : report.errors.back().code;
            receipt(DiagnosticAction::Recovery, report.operation, related, 0, recovery, mapping.current,
                    report.resourcesRetained);
        }
    }
}

Result<LifecycleSnapshot> RuntimeDiagnostics::resync()
{
    return state_->snapshot();
}

Task<CleanupReport> RuntimeDiagnostics::close()
{
    state_->snapshot();
    state_->closed = true;
    state_->sink = {};
    state_->pending.clear();
    return scope_.close();
}
} // namespace plugin_runtime::host
