/** @file scoped_timer.hpp
 * @brief 为当前插件代次托管单次和固定延迟计时，清理等待在途回调。
 */
#pragma once

#include <plugin_runtime/clock.hpp>
#include <plugin_runtime/effect.hpp>

namespace plugin_runtime {
class Context;

/** @brief 句柄可复制，释放句柄不取消任务。到期和业务完成都经 owner 调度器处理。 */
class ScopedTimer {
public:
    /** @brief 返回本轮全部异步工作的任务。回调不得等待自身的 finished 或 close。 */
    using Callback = std::function<Task<void>(CancellationToken)>;

    /** @brief 仅调用一次，零延迟也不内联。返回成功表示已登记 effect。 */
    static Result<ScopedTimer> after(const Context& owner, std::shared_ptr<IScheduler> scheduler,
                                     std::shared_ptr<IClock> clock, std::chrono::milliseconds delay, Callback callback);
    /** @brief 每次成功后等待一个正周期，首轮同样延迟。业务暂时冻结时跳过该轮，回调失败时终止。 */
    static Result<ScopedTimer> interval(const Context& owner, std::shared_ptr<IScheduler> scheduler,
                                        std::shared_ptr<IClock> clock, std::chrono::milliseconds period, Callback callback);
    /** @brief 观察首次计时登记，包括时钟拒绝或初始化期间取消。 */
    Task<void> ready() const { return effect_.ready(); }
    /** @brief 观察单次成功、取消或运行错误。正常终止自动请求清理，不代表已经静止。 */
    Task<void> finished() const { return finished_; }
    /** @brief owner 线程请求取消并等待正在执行的任务及业务闭包释放。 */
    Task<CleanupReport> close() const { return effect_.close(); }

private:
    /** @brief 与所属实例共享同一份清理和结果回执。 */
    ScopedTimer(EffectToken effect, Task<void> finished) : effect_(std::move(effect)), finished_(std::move(finished)) {}
    /** @brief 两类定时器共用准入、初始化和退役路径。 */
    static Result<ScopedTimer> start(const Context& owner, std::shared_ptr<IScheduler> scheduler,
                                     std::shared_ptr<IClock> clock, std::chrono::milliseconds delay, Callback callback,
                                     bool repeat);
    EffectToken effect_;
    Task<void> finished_;
};
} // namespace plugin_runtime
