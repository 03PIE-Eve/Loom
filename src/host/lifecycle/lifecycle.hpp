/** @file lifecycle.hpp
 * @brief 仅供受信工作台角色使用的生命周期协调服务。所有入口在宿主所属线程调用。
 */
#pragma once
#include <plugin_runtime/kernel.hpp>
#include <chrono>
#include <deque>
#include <functional>
#include <optional>

namespace plugin_runtime::host {
enum class Action { Install, Enable, Disable, Recreate, Update, Uninstall, Recover };
enum class Phase { Waiting, Executing, Applied, Failed, Cancelled, TimedOut };
enum class Installation { Absent, Installed, Staged, Removing };
enum class Enablement { Unconfigured, Disabled, Enabled, Mixed };
enum class ResourceState { Released, Resident, Draining, CleanupFailed };

/** @brief 安装选择与实际运行身份分列。无运行实例时不虚构运行版本。 */
struct PluginSnapshot {
    std::string moduleId, pluginId, installedVersion, installedHash;
    std::optional<std::string> runningVersion, nextVersion;
    RuntimeId runtime;
    GenerationId generation;
    std::uint64_t revision = 0;
    Installation installation = Installation::Absent;
    Enablement enablement = Enablement::Unconfigured;
    ResourceState resources = ResourceState::Released;
    bool busy = false;
    std::vector<InstanceSnapshot> instances;
};

/** @brief 已审阅的制品摘要不能充当文件定位或加载能力。 */
struct LifecycleRequest {
    Action action;
    std::string moduleId, candidateHash;
};

/** @brief 影响范围包含动态子树和实际消费者，实例、代次或配置变更后重新确认。 */
struct OperationPreview {
    LifecycleRequest request;
    PluginSnapshot before;
    std::vector<ReplacementMember> affected;
    bool waiting = false;
};

/** @brief 终态只保留历史值，不持有插件或操作句柄。 */
struct OperationSnapshot {
    OperationId id;
    Phase phase;
    std::optional<ErrorInfo> error;
};

/** @brief 取消后仍需等待事务真实完成，不能以接受取消作为结束信号。 */
struct Execution {
    Task<void> settled;
    std::function<Result<void>()> cancel;
};

/** @brief 宿主串行推进操作，管理器只取得审阅值，所有回调和活动操作都归宿主。 */
class LifecycleService final {
public:
    using Clock = std::chrono::steady_clock;
    using Inspect = std::function<Result<PluginSnapshot>(const std::string&)>;
    using Start = std::function<Result<Execution>(const OperationPreview&)>;
    /** @brief 绑定同一内核和调度器，回调在工作区关闭前有效。 */
    LifecycleService(std::shared_ptr<Kernel> kernel, std::shared_ptr<IScheduler> scheduler,
                     Inspect inspect, Start start, std::function<Clock::time_point()> now = Clock::now);
    LifecycleService(const LifecycleService&) = delete;
    LifecycleService& operator=(const LifecycleService&) = delete;
    /** @brief 读取安装索引与实际运行登记。 */
    Result<PluginSnapshot> inspect(const std::string& moduleId) const;
    /** @brief 只查询依赖图，不写目录、不装载候选。 */
    Result<OperationPreview> preview(const LifecycleRequest& request) const;
    /** @brief 复核确认时的范围与身份，排队后返回操作号。 */
    Result<OperationId> submit(const OperationPreview& confirmed);
    /** @brief 查询当前状态或最近的终态。 */
    Result<OperationSnapshot> observe(OperationId id) const;
    /** @brief 等待期间可直接取消，已启动操作由底层事务裁决。 */
    Result<void> cancel(OperationId id);
    /** @brief 仅接受经复核的恢复预览。 */
    Result<OperationId> recover(const OperationPreview& confirmed);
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
        Promise<void> done;
        std::optional<Execution> execution;
        bool starting = false;
    };
    std::shared_ptr<Kernel> kernel_;
    std::shared_ptr<IScheduler> scheduler_;
    Inspect inspect_;
    Start start_;
    std::function<Clock::time_point()> now_;
    std::optional<Active> active_;
    std::deque<OperationSnapshot> history_;
};
} // namespace plugin_runtime::host
