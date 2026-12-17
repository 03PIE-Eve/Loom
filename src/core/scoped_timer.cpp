/** @file scoped_timer.cpp
 * @brief 将时钟的单次唤醒转发到 owner，业务闭包只由所属代次的 effect 持有。
 */
#include <plugin_runtime/scoped_timer.hpp>
#include <plugin_runtime/instance.hpp>
#include <optional>

namespace plugin_runtime {
namespace {
/** @brief 每个计时器独立排空，不关闭共用时钟。可变字段只在 owner 线程访问。 */
struct Timer : std::enable_shared_from_this<Timer> {
    /** @brief 拷贝弱实例上下文供每次进入业务前复核。 */
    explicit Timer(const Context& context) : owner(context) {}

    Context owner;
    std::shared_ptr<IScheduler> scheduler;
    std::shared_ptr<IClock> clock;
    ScopedTimer::Callback callback;
    std::chrono::milliseconds delay{};
    bool repeat = false;
    bool running = false;
    CancellationToken cancellation;
    TimerToken pending;
    std::optional<EffectToken> effect;
    Promise<void> finished;
    Promise<void> drained;

    /** @brief 未进入业务时尝试回 owner 撤销资源。丢失在途回调结算时仍须保留资源。 */
    void watch(const Task<void>& receipt, bool inFlight) const
    {
        std::weak_ptr<IScheduler> queue = scheduler;
        detail::TaskAccess::observe(receipt, [queue, weak = weak_from_this(), result = finished,
                                              barrier = drained, inFlight](Task<void>::Snapshot r) {
            if (r->hasValue()) return;
            const bool first = result.reject(r->error());
            if (inFlight) {
                barrier.reject(r->error());
                return;
            }
            // 拒投可能发生在工作线程，不能在这里强持或析构插件闭包。
            if (!first) return;
            if (auto target = queue.lock()) {
                try {
                    target->post({[weak] {
                        if (auto self = weak.lock(); self && self->effect) self->effect->close();
                    }, {}});
                } catch (...) { /* 调度器仍然拒投，由显式 close 或实例停止接管。 */ }
            }
        });
    }

    /** @brief 时钟可能在取消后长期持有任务，故唤醒记录不捕获业务对象或插件闭包。 */
    Result<void> arm()
    {
        Promise<void> wake;
        try {
            auto registration = clock->after(delay, {
                [wake] { wake.resolve(); },
                [wake] { wake.reject(makeError(ErrorCode::ClockClosed, "timer discarded")); }
            });
            if (!registration.hasValue()) return Result<void>::failure(registration.error());
            pending = registration.value();
        } catch (...) {
            return Result<void>::failure(makeError(ErrorCode::CallbackFailed, "clock registration threw"));
        }
        watch(wake.task().thenOn(scheduler, [weak = weak_from_this()](const Result<void>& result) {
            if (auto self = weak.lock()) self->fire(result);
        }), false);
        return Result<void>::success();
    }

    /** @brief 先固定执行屏障，回调内重入 stop 时同样要等真实返回任务。 */
    void fire(const Result<void>& wake)
    {
        if (cancellation.isCancellationRequested()) return;
        if (!wake.hasValue()) return finish(wake);
        auto access = owner.identity();
        if (!access.hasValue()) {
            // 兄弟 effect 清理或换版冻结可能暂时阻止业务。跳过这一轮，不补发或绕过门禁。
            if (repeat && access.error().code == ErrorCode::ContextClosing)
                return finish(Result<void>::success());
            return finish(Result<void>::failure(access.error()));
        }
        running = true;
        try {
            auto work = callback(cancellation);
            if (detail::TaskAccess::sameTask(work, finished.task()))
                return finish(Result<void>::failure(makeError(ErrorCode::CleanupCycle, "timer waits on itself")));
            watch(work.thenOn(scheduler, [weak = weak_from_this()](const Result<void>& result) {
                if (auto self = weak.lock()) self->finish(result);
            }), true);
        } catch (...) {
            finish(Result<void>::failure(makeError(ErrorCode::CallbackFailed, "timer callback threw")));
        }
    }

    /** @brief 本轮结算后才重新计时。业务错误不冒充清理失败，终结后自动撤销 effect。 */
    void finish(const Result<void>& result)
    {
        running = false;
        if (!result.hasValue()) finished.reject(result.error());
        else if (cancellation.isCancellationRequested())
            finished.reject(makeError(ErrorCode::OperationCancelled, "timer cancelled"));
        else if (repeat) {
            auto next = arm();
            if (next.hasValue()) return;
            finished.reject(next.error());
        } else finished.resolve();
        if (effect) effect->close();
        drained.resolve();
    }

    /** @brief 解除与所属 effect 的回引，尚在执行时由真实回调完成通知解除屏障。 */
    Task<void> close()
    {
        effect.reset();
        pending.cancel();
        if (!running) {
            finished.reject(makeError(ErrorCode::OperationCancelled, "timer cancelled"));
            drained.resolve();
        }
        return drained.task();
    }
};
} // namespace

Result<ScopedTimer> ScopedTimer::start(const Context& owner, std::shared_ptr<IScheduler> scheduler,
                                        std::shared_ptr<IClock> clock, std::chrono::milliseconds delay,
                                        Callback callback, bool repeat)
{
    if (!callback || !clock || !scheduler || !owner.usesScheduler(scheduler) ||
        delay.count() < 0 || (repeat && delay.count() == 0))
        return Result<ScopedTimer>::failure(makeError(ErrorCode::InvalidArgument, "invalid scoped timer"));
    auto timer = std::make_shared<Timer>(owner);
    timer->scheduler = std::move(scheduler);
    timer->clock = std::move(clock);
    timer->callback = std::move(callback);
    timer->delay = delay;
    timer->repeat = repeat;
    auto effect = owner.effect([timer](EffectSetupContext setup) {
        timer->cancellation = setup.cancellation();
        auto cleanup = setup.addCleanup([timer] { return timer->close(); });
        if (!cleanup.hasValue()) return failedTask(cleanup.error());
        auto armed = timer->arm();
        if (armed.hasValue()) return completedTask();
        timer->finished.reject(armed.error());
        return failedTask(armed.error());
    }, repeat ? "timer.interval" : "timer.after");
    if (!effect.hasValue()) return Result<ScopedTimer>::failure(effect.error());
    timer->effect.emplace(effect.value());
    return Result<ScopedTimer>::success(ScopedTimer(effect.value(), timer->finished.task()));
}

Result<ScopedTimer> ScopedTimer::after(const Context& owner, std::shared_ptr<IScheduler> scheduler,
                                        std::shared_ptr<IClock> clock, std::chrono::milliseconds delay,
                                        Callback callback)
{
    return start(owner, std::move(scheduler), std::move(clock), delay, std::move(callback), false);
}

Result<ScopedTimer> ScopedTimer::interval(const Context& owner, std::shared_ptr<IScheduler> scheduler,
                                           std::shared_ptr<IClock> clock, std::chrono::milliseconds period,
                                           Callback callback)
{
    return start(owner, std::move(scheduler), std::move(clock), period, std::move(callback), true);
}
} // namespace plugin_runtime
