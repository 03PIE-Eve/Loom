/** @file lifecycle.hpp
 * @brief 仅供受信工作台角色使用的生命周期协调服务。所有入口在宿主所属线程调用。
 */
#pragma once
#include "lifecycle_types.hpp"
#include <chrono>
#include <deque>
#include <functional>
#include <optional>

namespace plugin_runtime::host {
class RuntimeDiagnostics;
/** @brief 取消后仍需等待事务真实完成，不能以接受取消作为结束信号。 */
struct Execution {
    Task<void> settled;
    std::function<Result<void>()> cancel;
    /** @brief 仅多阶段异步事务需要在宿主线程检查后续提交。 */
    std::function<void()> poll = {};
};

/** @brief 宿主串行推进操作，管理器只取得审阅值，所有回调和活动操作都归宿主。 */
class LifecycleService final {
public:
    using Clock = std::chrono::steady_clock;
    using Inspect = std::function<Result<PluginSnapshot>(const std::string&)>;
    using Start = std::function<Result<Execution>(const OperationPreview&)>;
    /** @brief 绑定同一内核和调度器，回调在工作区关闭前有效。 */
    LifecycleService(std::shared_ptr<Kernel> kernel, std::shared_ptr<IScheduler> scheduler,
                     Inspect inspect, std::function<Clock::time_point()> now = Clock::now);
    LifecycleService(const LifecycleService&) = delete;
    LifecycleService& operator=(const LifecycleService&) = delete;
    /** @brief 宿主可选的弱诊断接收端，不参与操作准入或结算。 */
    void setDiagnostics(std::weak_ptr<RuntimeDiagnostics> diagnostics) { diagnostics_ = std::move(diagnostics); }
    /** @brief 读取安装索引与实际运行登记。 */
    Result<PluginSnapshot> inspect(const std::string& moduleId) const;
    /** @brief 只查询依赖图，不写目录、不装载候选。 */
    Result<OperationPreview> preview(const LifecycleRequest& request) const;
    /** @brief 复核确认时的范围与身份，排队后返回操作号。 */
    Result<OperationId> submit(const OperationPreview& confirmed, Start start);
    /** @brief 在同一份目录快照上投影活动操作与最后一次结算，不为每个插件重新读盘。 */
    void describe(PluginSnapshot& state) const;
    /** @brief 工作台关闭或取消时读取当前操作标识。 */
    std::optional<OperationId> current() const;
    /** @brief 查询当前状态或最近的终态。 */
    Result<OperationSnapshot> observe(OperationId id) const;
    /** @brief 等待期间可直接取消，已启动操作由底层事务裁决。 */
    Result<void> cancel(OperationId id);
    /** @brief 由宿主事件循环推进，等待空闲期间不占用目录锁。 */
    Result<void> advance();
    /** @brief 取得完成信号，管理器退出不影响操作。 */
    Result<Task<void>> completion(OperationId id) const;

private:
    /** @brief 执行前重新核对内核和安装索引。 */
    Result<OperationPreview> validate(const OperationPreview& confirmed) const;
    /** @brief 先发布终态并解除操作占用，再通知可能重入的观察者。 */
    void finish(Phase phase, std::optional<ErrorInfo> error = {});
    /** @brief 仅在宿主内保存的短期执行记录。 */
    struct Active {
        OperationId id;
        OperationPreview preview;
        Clock::time_point deadline;
        Start start;
        Promise<void> done;
        std::optional<Execution> execution;
        bool starting = false;
    };
    std::shared_ptr<Kernel> kernel_;
    std::shared_ptr<IScheduler> scheduler_;
    Inspect inspect_;
    std::weak_ptr<RuntimeDiagnostics> diagnostics_;
    std::function<Clock::time_point()> now_;
    std::optional<Active> active_;
    std::deque<OperationSnapshot> history_;
};
} // namespace plugin_runtime::host
