/** @file lifecycle.cpp
 * @brief 用实际替换闭包和在途调用核验影响范围，不建立业务租约。
 */
#include "lifecycle.hpp"
#include <algorithm>
#include <stdexcept>

namespace plugin_runtime::host {

LifecycleService::LifecycleService(std::shared_ptr<Kernel> kernel, std::shared_ptr<IScheduler> scheduler,
                                   Inspect inspect, Start start, std::function<Clock::time_point()> now)
    : kernel_(std::move(kernel)), scheduler_(std::move(scheduler)), inspect_(std::move(inspect)),
      start_(std::move(start)), now_(std::move(now))
{
    if (!kernel_ || !scheduler_ || !kernel_->usesScheduler(scheduler_) || !inspect_ || !start_ || !now_)
        throw std::invalid_argument("Lifecycle requires an owner kernel, scheduler and operation callbacks");
}

Result<PluginSnapshot> LifecycleService::inspect(const std::string& id) const
{
    using Output = Result<PluginSnapshot>;
    if (!scheduler_->isCurrentThread())
        return Output::failure(makeError(ErrorCode::WrongThread, "Lifecycle inspection requires owner"));
    if (id.empty()) return Output::failure(makeError(ErrorCode::InvalidArgument, "Missing module identity"));
    try {
        return inspect_(id);
    } catch (...) {
        return Output::failure(makeError(ErrorCode::CallbackFailed, "Lifecycle inspection failed"));
    }
}

Result<OperationPreview> LifecycleService::preview(const LifecycleRequest& request) const
{
    using Output = Result<OperationPreview>;
    auto state = inspect(request.moduleId);
    if (!state.hasValue()) return Output::failure(state.error());
    if (state.value().moduleId != request.moduleId ||
        ((request.action == Action::Update || request.action == Action::Install) && request.candidateHash.empty()))
        return Output::failure(makeError(ErrorCode::InvalidArgument, "Missing or inconsistent package identity"));
    OperationPreview result{request, std::move(state).value(), {}, false};
    result.waiting = result.before.busy;
    if (!result.before.runtime.valid()) return Output::success(std::move(result));
    auto scope = kernel_->replacementClosure({result.before.runtime});
    if (!scope.hasValue()) return Output::failure(scope.error());
    result.affected = std::move(scope).value().members;
    auto graph = kernel_->services().dependencyGraph();
    if (!graph.hasValue()) return Output::failure(graph.error());
    for (const auto& binding : graph.value().bindings) {
        if (!binding.binding.activeCalls) continue;
        for (const auto& member : result.affected) {
            if (binding.provider == member.instance ||
                std::any_of(binding.consumers.begin(), binding.consumers.end(), [&](const auto& consumer) {
                    return consumer.instance == member.instance && consumer.activeCalls != 0;
                })) {
                result.waiting = true;
                break;
            }
        }
    }
    return Output::success(std::move(result));
}

Result<OperationPreview> LifecycleService::validate(const OperationPreview& confirmed) const
{
    auto fresh = preview(confirmed.request);
    if (!fresh.hasValue()) return fresh;
    const auto& current = fresh.value();
    const auto& a = confirmed.before;
    const auto& b = current.before;
    if (a.moduleId != b.moduleId || a.pluginId != b.pluginId || a.runtime != b.runtime ||
        a.generation != b.generation || a.revision != b.revision || a.installedHash != b.installedHash ||
        a.installation != b.installation || a.enablement != b.enablement ||
        confirmed.affected != current.affected)
        return Result<OperationPreview>::failure(makeError(ErrorCode::ConfigConflict,
            "Lifecycle target or dependency scope changed. Review the new preview."));
    return fresh;
}

Result<OperationId> LifecycleService::submit(const OperationPreview& confirmed)
{
    using Output = Result<OperationId>;
    auto current = validate(confirmed);
    if (!current.hasValue()) return Output::failure(current.error());
    if (active_) return Output::failure(makeError(ErrorCode::ConfigConflict, "Lifecycle transaction in progress"));
    const auto id = allocateOperationId();
    active_.emplace(Active{id, std::move(current).value(), now_() + std::chrono::seconds(120), {}, {}, false});
    return Output::success(id);
}

Result<OperationSnapshot> LifecycleService::observe(OperationId id) const
{
    using Output = Result<OperationSnapshot>;
    if (!scheduler_->isCurrentThread())
        return Output::failure(makeError(ErrorCode::WrongThread, "Lifecycle observation requires owner"));
    if (active_ && active_->id == id)
        return Output::success({id, active_->execution || active_->starting ? Phase::Executing : Phase::Waiting, {}});
    for (const auto& item : history_)
        if (item.id == id) return Output::success(item);
    return Output::failure(makeError(ErrorCode::InvalidArgument, "Unknown lifecycle operation"));
}

Result<Task<void>> LifecycleService::completion(OperationId id) const
{
    auto state = observe(id);
    if (!state.hasValue()) return Result<Task<void>>::failure(state.error());
    if (active_ && active_->id == id) return Result<Task<void>>::success(active_->done.task());
    return Result<Task<void>>::success(state.value().error ? failedTask(*state.value().error) : completedTask());
}

Result<void> LifecycleService::cancel(OperationId id)
{
    auto state = observe(id);
    if (!state.hasValue()) return Result<void>::failure(state.error());
    if (!active_ || active_->id != id || active_->starting)
        return Result<void>::failure(makeError(ErrorCode::ConfigConflict, "Operation cannot be cancelled"));
    if (active_->execution) {
        auto cancel = active_->execution->cancel;
        try {
            if (cancel) return cancel();
        } catch (...) {
            return Result<void>::failure(makeError(ErrorCode::CallbackFailed, "Cancellation callback failed"));
        }
        return Result<void>::failure(makeError(ErrorCode::ConfigConflict, "Operation already committed"));
    }
    finish(Phase::Cancelled, makeError(ErrorCode::OperationCancelled, "Cancelled before replacement"));
    return Result<void>::success();
}

Result<OperationId> LifecycleService::recover(const OperationPreview& confirmed)
{
    if (confirmed.request.action != Action::Recover)
        return Result<OperationId>::failure(makeError(ErrorCode::InvalidArgument, "Recovery preview required"));
    return submit(confirmed);
}

void LifecycleService::finish(Phase phase, std::optional<ErrorInfo> error)
{
    constexpr std::size_t historyLimit = 128;
    auto done = active_->done;
    history_.push_back({active_->id, phase, error});
    if (history_.size() > historyLimit) history_.pop_front();
    active_.reset();
    if (error) done.reject(*error);
    else done.resolve();
}

Result<void> LifecycleService::advance()
{
    if (!scheduler_->isCurrentThread())
        return Result<void>::failure(makeError(ErrorCode::WrongThread, "Lifecycle progress requires owner"));
    if (!active_ || active_->starting) return Result<void>::success();
    if (!active_->execution) {
        if (now_() >= active_->deadline) {
            finish(Phase::TimedOut, makeError(ErrorCode::CleanupTimeout, "Timed out waiting for a safe point"));
            return Result<void>::success();
        }
        active_->starting = true;
        auto fresh = validate(active_->preview);
        if (!fresh.hasValue()) {
            finish(Phase::Failed, fresh.error());
            return Result<void>::success();
        }
        if (fresh.value().waiting) {
            active_->starting = false;
            return Result<void>::success();
        }
        try {
            auto started = start_(fresh.value());
            if (!started.hasValue()) {
                finish(Phase::Failed, started.error());
                return Result<void>::success();
            }
            active_->execution.emplace(std::move(started).value());
            active_->starting = false;
        } catch (...) {
            finish(Phase::Failed, makeError(ErrorCode::CallbackFailed, "Host operation failed to start"));
            return Result<void>::success();
        }
    }
    auto result = active_->execution->settled.tryResult();
    if (result && result->hasValue()) finish(Phase::Applied);
    else if (result) finish(result->error().code == ErrorCode::OperationCancelled ? Phase::Cancelled : Phase::Failed,
                            result->error());
    return Result<void>::success();
}
} // namespace plugin_runtime::host
