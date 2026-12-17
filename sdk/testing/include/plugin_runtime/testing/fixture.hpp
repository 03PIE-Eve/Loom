/** @file fixture.hpp
 * @brief 用手动队列与虚拟时钟驱动真实 Kernel，显式检查测试结束时的资源。
 */
#pragma once

#include <plugin_runtime/kernel.hpp>
#include <plugin_runtime/testing/fake_clock.hpp>
#include <plugin_runtime/testing/fake_scheduler.hpp>
#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <utility>

namespace plugin_runtime::testing {
/** @brief 在真实手动队列前模拟一次拒投，不改变调度器开放状态。 */
class FixtureScheduler final : public IScheduler {
public:
    /** @brief 仅拒绝下一次 post，拒绝时仍由调用方处理未入队的任务。 */
    void rejectNext() noexcept { reject_.store(true); }
    /** @brief 未拒绝的任务按 FakeScheduler 的顺序和所有权规则入队。 */
    bool post(ScheduledJob job) override
    {
        return !reject_.exchange(false) && queue_.post(std::move(job));
    }
    /** @brief 沿用队列创建线程。 */
    bool isCurrentThread() const noexcept override { return queue_.isCurrentThread(); }
    /** @brief 返回实际队列开放状态。 */
    bool isOpen() const override { return queue_.isOpen(); }

private:
    friend class Fixture;
    FakeScheduler queue_;
    std::atomic_bool reject_{false};
};

/** @brief 在创建线程推进插件测试，外部生产者停止后必须显式检查 finish。 */
class Fixture final {
public:
    const std::shared_ptr<FixtureScheduler> scheduler = std::make_shared<FixtureScheduler>();
    const std::shared_ptr<FakeClock> clock = std::make_shared<FakeClock>();
    Kernel kernel;

    /** @brief 每个测试有独立内核和准入预算。 */
    explicit Fixture(KernelLimits limits = {}) : kernel(scheduler, limits) {}

    /** @brief 排空已入队任务，不跨过尚未触发的定时器。 */
    [[nodiscard]] Result<std::size_t> drain(std::size_t limit = 10000)
    {
        return scheduler->queue_.runUntilIdle(limit);
    }

    /** @brief 先触发期限内的时钟任务，再用剩余步数排空调度器。 */
    [[nodiscard]] Result<std::size_t> advance(std::chrono::milliseconds amount, std::size_t limit = 10000)
    {
        const auto timers = clock->advance(amount, limit);
        if (!timers.hasValue()) return timers;
        const auto jobs = drain(limit - timers.value());
        if (!jobs.hasValue()) return jobs;
        return Result<std::size_t>::success(timers.value() + jobs.value());
    }

    /** @brief 发布外部模拟服务，调用方持有句柄并在 finish 前显式撤回。 */
    template<class T>
    [[nodiscard]] Result<ProviderHandle> publish(ServiceKey key, std::shared_ptr<T> service, ServiceMetadata metadata = {})
    {
        auto staged = kernel.services().stage(std::move(key), std::move(service), std::move(metadata));
        if (!staged.hasValue()) return staged;
        const auto published = staged.value().publish();
        if (published.hasValue()) return staged;
        auto error = published.error();
        const auto retired = staged.value().retire();
        const auto released = retired.hasValue() ? staged.value().release() : retired;
        if (!released.hasValue()) error.causes.push_back(released.error());
        return Result<ProviderHandle>::failure(std::move(error));
    }

    /** @brief 退役并尝试释放服务。在途调用仍持有租约时保留原句柄以便稍后重试。 */
    [[nodiscard]] Result<void> withdraw(const ProviderHandle& provider, std::size_t limit = 10000)
    {
        auto retired = provider.retire();
        if (!retired.hasValue()) return retired;
        auto jobs = drain(limit);
        if (!jobs.hasValue()) return Result<void>::failure(jobs.error());
        return provider.release();
    }

    /**
     * @brief 请求停止并核对清理回执、整棵实例树、绑定及活动定时器。
     * @return 仍有阻塞时返回带资源标识的诊断，不销毁队列，可解除阻塞后再次检查。
     */
    [[nodiscard]] Result<void> finish(std::size_t limit = 10000)
    {
        if (!scheduler->isCurrentThread())
            return Result<void>::failure(makeError(ErrorCode::WrongThread, "finish requires owner thread"));
        const auto stopped = kernel.close();
        const auto jobs = drain(limit);
        if (!jobs.hasValue()) return Result<void>::failure(jobs.error());

        const auto report = stopped.tryResult();
        if (report && !report->hasValue()) return Result<void>::failure(report->error());
        // 已取消的定时任务仍可持有捕获。其析构可能再次投递工作，须在核对账目之前排空。
        if (report && report->value().quiescent && clock->pending() == 0) {
            clock->close().value();
            const auto remaining = drain(limit - jobs.value());
            if (!remaining.hasValue()) return Result<void>::failure(remaining.error());
        }
        const auto tree = kernel.snapshot(KernelView::Tree).value();
        const auto bindings = kernel.services().snapshot().value();
        if (!report || !report->value().quiescent || !report->value().errors.empty() || tree.deliveryBlocked ||
            !tree.instances.empty() || !bindings.empty() || clock->pending()) {
            auto error = makeError(ErrorCode::CleanupFailed, report ? "fixture cleanup" : "kernel close pending");
            if (report) error.causes = report->value().errors;
            if (tree.deliveryBlocked) error.message += " delivery blocked";
            for (const auto& instance : tree.instances) {
                error.message += " instance=" + std::to_string(instance.instance.value()) +
                                 " leases=" + std::to_string(instance.committedLeases);
                for (const auto& effect : instance.resources.effects)
                    error.message += " effect=" + effect.label;
                if (instance.finalizers)
                    for (const auto& effect : instance.finalizers->effects)
                        error.message += " finalizer=" + effect.label;
            }
            for (const auto& binding : bindings)
                error.message += " service=" + binding.key.name + " binding=" + std::to_string(binding.id.value()) +
                                 " calls=" + std::to_string(binding.activeCalls);
            if (clock->pending()) error.message += " timers=" + std::to_string(clock->pending());
            return Result<void>::failure(std::move(error));
        }

        scheduler->queue_.close();
        return Result<void>::success();
    }
};
} // namespace plugin_runtime::testing
