/** @file lifecycle_p.hpp
 * @brief 记录内核事件，分离原子提交和允许调度的时点。
 */
#pragma once
#include <plugin_runtime/lifecycle.hpp>
#include <memory>

namespace plugin_runtime::detail {
struct LifecycleJournal;
/** @brief 延后最外层状态写入期间的诊断投递，避免 scheduler.post 重入半提交状态。 */
class LifecycleTurn final {
public:
    /** @brief 未订阅的注册表不建立观察状态。 */
    explicit LifecycleTurn(std::shared_ptr<LifecycleJournal> journal) noexcept;
    /** @brief 最外层退出时才允许调度。 */
    ~LifecycleTurn();
    LifecycleTurn(const LifecycleTurn&) = delete;
    LifecycleTurn& operator=(const LifecycleTurn&) = delete;
private:
    std::shared_ptr<LifecycleJournal> journal_;
};
/** @brief 原子提交期间传入 defer，仅在固定缓冲中写值。 */
void recordLifecycle(const std::shared_ptr<LifecycleJournal>& journal, LifecycleEvent event, bool defer = false) noexcept;
/** @brief 离开原子提交区后合并投递。 */
void flushLifecycle(const std::shared_ptr<LifecycleJournal>& journal) noexcept;
} // namespace plugin_runtime::detail
