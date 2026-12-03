/** @file replacement_delivery.cpp
 * @brief 在真实 Scope 释放通知中验证 owner 与工作线程拒投的结算顺序。
 */
#include "../../src/replacement/operation_p.hpp"
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace plugin_runtime;
namespace {
enum class Timing { BeforeRelease, DuringRelease, ThrowDuringRelease };

void check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void exercise(Timing timing)
{
    auto scheduler = std::make_shared<testing::FakeScheduler>();
    auto kernel = std::make_shared<Kernel>(scheduler);
    auto runtime = kernel->registerPlugin("provider", [](Context) { return completedTask(); }).value();
    auto instance = kernel->mount(runtime).value();
    scheduler->runUntilIdle().value();
    auto scope = std::make_shared<ReplacementScope>(kernel->reserveReplacement({runtime.id()}).value());
    auto control = std::make_shared<detail::ReplacementOperationControl>();
    control->execution = std::make_unique<detail::Execution>();
    control->execution->scope = scope;
    const auto gate = control->delivery;
    gate->scopeFailure = detail::CoreReplacementAccess::failureSignal(*scope, *kernel);
    const auto released = kernel->whenReplacementReleased(scope->snapshot().value().operation);
    auto reject = [gate] {
        std::thread worker([gate] { gate->fail(makeError(ErrorCode::SchedulerClosed, "worker rejection")); });
        worker.join();
    };
    if (timing == Timing::BeforeRelease)
        reject();
    else
        detail::TaskAccess::observe(released, [&](Task<void>::Snapshot) {
            if (timing == Timing::ThrowDuringRelease)
                throw std::runtime_error("release notification failed");
            reject();
        });

    control->settle(ReplacementOutcome::Cancelled, false);
    const auto result = gate->done.task().tryResult();
    check(static_cast<bool>(result), "settlement missing");
    if (timing == Timing::BeforeRelease) {
        check(!result->hasValue() && result->error().code == ErrorCode::SchedulerClosed, "worker result lost");
        check(!released.isReady() && control->execution && gate->blocked() && gate->scopeFailure->load(),
              "blocked operation lost its actual claim");
    } else if (timing == Timing::DuringRelease) {
        check(result->hasValue() && result->value().outcome == ReplacementOutcome::Cancelled &&
                  !result->value().resourcesRetained, "late rejection overwrote owner settlement");
        check(released.isReady() && !control->execution && !gate->blocked() && !gate->scopeFailure->load(),
              "released operation reported a blocked scope");
    } else {
        check(result->hasValue() && result->value().outcome == ReplacementOutcome::Failed &&
                  result->value().resourcesRetained && !result->value().errors.empty(),
              "release exception left an unresolved or successful result");
    }
    kernel->close();
    scheduler->runUntilIdle().value();
}
} // namespace

int main()
{
    try {
        exercise(Timing::BeforeRelease);
        exercise(Timing::DuringRelease);
        exercise(Timing::ThrowDuringRelease);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
