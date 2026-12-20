/** @file lifecycle.cpp
 * @brief 用实际替换闭包和在途调用核验影响范围，不建立业务租约。
 */
#include "lifecycle.hpp"
#include "../../core/replacement_inspect_p.hpp"
#include "diagnostics.hpp"
#include <algorithm>
#include <stdexcept>

namespace plugin_runtime::host {

LifecycleService::LifecycleService(std::shared_ptr<Kernel> kernel, std::shared_ptr<IScheduler> scheduler,
                                   Inspect inspect, std::function<Clock::time_point()> now)
    : kernel_(std::move(kernel)), scheduler_(std::move(scheduler)), inspect_(std::move(inspect)),
      now_(std::move(now))
{
    if (!kernel_ || !scheduler_ || !kernel_->usesScheduler(scheduler_) || !inspect_ || !now_)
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
    if (state.value().blocked)
        return Output::failure(makeError(ErrorCode::ConfigConflict, "Workspace is not ready for lifecycle operations"));
    if (state.value().moduleId != request.moduleId ||
        ((request.action == Action::Update || request.action == Action::Install) && request.candidateHash.empty()))
        return Output::failure(makeError(ErrorCode::InvalidArgument, "Missing or inconsistent package identity"));
    OperationPreview result{request, std::move(state).value(), {}, false};
    result.waiting = result.before.busy;
    if (request.mode == ApplyMode::OnRestart || !result.before.runtime.valid()) return Output::success(std::move(result));
    auto scope = request.action == Action::Update && request.mode == ApplyMode::WhenIdle
        ? plugin_runtime::detail::CoreReplacementAccess::reviewUpdate(*kernel_, result.before.runtime)
        : kernel_->replacementClosure({result.before.runtime});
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
        a.installation != b.installation || a.enablement != b.enablement || a.unavailable != b.unavailable ||
        a.configured != b.configured || a.missingFile != b.missingFile ||
        a.installedVersion != b.installedVersion || a.runningVersion != b.runningVersion ||
        confirmed.affected != current.affected)
        return Result<OperationPreview>::failure(makeError(ErrorCode::ConfigConflict,
            "Lifecycle target or dependency scope changed. Review the new preview."));
    return fresh;
}

Result<OperationId> LifecycleService::submit(const OperationPreview& confirmed, Start start)
{
    using Output = Result<OperationId>;
    auto current = validate(confirmed);
    if (!current.hasValue()) return Output::failure(current.error());
    if (active_) return Output::failure(makeError(ErrorCode::ConfigConflict, "Lifecycle transaction in progress"));
    if (!start) return Output::failure(makeError(ErrorCode::InvalidArgument, "Missing lifecycle executor"));
    const auto id = allocateOperationId();
    active_.emplace(Active{id, std::move(current).value(), now_() + std::chrono::seconds(120),
                           std::move(start), {}, {}, false});
    return Output::success(id);
}

std::optional<OperationId> LifecycleService::current() const
{
    if (!scheduler_->isCurrentThread() || !active_) return {};
    return active_->id;
}

void LifecycleService::describe(PluginSnapshot& state) const
{
    if (!scheduler_->isCurrentThread()) return;
    if (active_ && active_->preview.request.moduleId == state.moduleId) {
        const auto& request = active_->preview.request;
        const bool executing = active_->execution || active_->starting;
        state.operation = active_->id;
        state.busy = true;
        if (request.action == Action::Uninstall && executing) state.installation = Installation::Removing;
        if (request.action == Action::Install && executing) state.installation = Installation::Staged;
        if (request.action == Action::Update)
            state.update = executing ? UpdateState::Switching : UpdateState::Waiting;
        if (!request.candidateVersion.empty() && request.candidateVersion != state.runningVersion)
            state.nextVersion = request.candidateVersion;
        return;
    }
    const auto found = std::find_if(history_.rbegin(), history_.rend(), [&](const auto& event) {
        return event.request.moduleId == state.moduleId;
    });
    if (found == history_.rend()) return;
    state.operation = found->id;
    if (found->error) state.diagnostics.push_back(*found->error);
    if (found->request.action != Action::Update || state.update == UpdateState::RestartRequired) return;
    if (found->phase == Phase::Failed || found->phase == Phase::TimedOut) state.update = UpdateState::Failed;
    if (found->phase == Phase::Applied && state.runningVersion && state.runningVersion == found->request.candidateVersion &&
        state.installedHash == found->request.candidateHash)
        state.update = UpdateState::Applied;
}

Result<OperationSnapshot> LifecycleService::observe(OperationId id) const
{
    using Output = Result<OperationSnapshot>;
    if (!scheduler_->isCurrentThread())
        return Output::failure(makeError(ErrorCode::WrongThread, "Lifecycle observation requires owner"));
    if (active_ && active_->id == id)
        return Output::success({id, active_->execution || active_->starting ? Phase::Executing : Phase::Waiting,
                                {}, active_->preview.request});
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
    finish(Phase::Cancelled, makeError(ErrorCode::OperationCancelled, "Cancelled before execution"));
    return Result<void>::success();
}

void LifecycleService::finish(Phase phase, std::optional<ErrorInfo> error)
{
    constexpr std::size_t historyLimit = 128;
    auto done = active_->done;
    history_.push_back({active_->id, phase, error, active_->preview.request});
    if (history_.size() > historyLimit) history_.pop_front();
    const auto operation = active_->id;
    const auto action = active_->preview.request.action;
    auto affected = std::move(active_->preview.affected);
    active_.reset();
    if (auto output = diagnostics_.lock()) {
        DiagnosticAction kind = DiagnosticAction::Installation;
        switch (action) {
        case Action::Install: break;
        case Action::Enable: kind = DiagnosticAction::Enable; break;
        case Action::Disable: kind = DiagnosticAction::Disable; break;
        case Action::Recreate: kind = DiagnosticAction::Recreate; break;
        case Action::Update: kind = DiagnosticAction::Replacement; break;
        case Action::Uninstall: kind = DiagnosticAction::Uninstall; break;
        case Action::Recover: kind = DiagnosticAction::Recovery; break;
        }
        std::optional<ErrorCode> code;
        if (error) code = error->code;
        if (affected.empty()) output->receipt(kind, operation, {}, 0, code);
        for (const auto& member : affected)
            output->receipt(kind, operation, {}, member.revision, code, member.instance);
    }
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
            auto started = active_->start(fresh.value());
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
    if (active_->execution->poll) {
        active_->starting = true;
        try {
            active_->execution->poll();
        } catch (...) {
            finish(Phase::Failed, makeError(ErrorCode::CallbackFailed, "Host operation progress failed"));
            return Result<void>::success();
        }
        active_->starting = false;
    }
    auto result = active_->execution->settled.tryResult();
    if (result && result->hasValue()) finish(Phase::Applied);
    else if (result) finish(result->error().code == ErrorCode::OperationCancelled ? Phase::Cancelled : Phase::Failed,
                            result->error());
    return Result<void>::success();
}
} // namespace plugin_runtime::host
