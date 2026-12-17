/** @file lifecycle_types.hpp
 * @brief 宿主和受信管理器共享的生命周期值类型。快照不授予实例、文件或服务的控制权。
 */
#pragma once
#include <plugin_runtime/kernel.hpp>
#include <optional>

namespace plugin_runtime::host {
enum class Action { Install, Enable, Disable, Recreate, Update, Uninstall, Recover };
enum class ApplyMode { Reconcile, OnRestart, WhenIdle };
enum class Phase { Waiting, Executing, Applied, Failed, Cancelled, TimedOut };
enum class Installation { Absent, Installed, Staged, Removing };
enum class Enablement { Unconfigured, Disabled, Enabled, Mixed };
enum class Running { Stopped, Pending, Starting, Active, Draining, Failed, Mixed };
enum class UpdateState { Idle, Waiting, Switching, Applied, RestartRequired, Failed };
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
    Running running = Running::Stopped;
    UpdateState update = UpdateState::Idle;
    ResourceState resources = ResourceState::Released;
    std::size_t configured = 0;
    bool busy = false, unavailable = false, blocked = false, missingFile = false;
    bool canRecreate = false, canRecover = false;
    std::optional<OperationId> operation;
    std::vector<ErrorInfo> diagnostics;
    std::vector<InstanceSnapshot> instances;
};

/** @brief 已审阅的制品摘要不能充当文件定位或加载能力。 */
struct LifecycleRequest {
    Action action;
    std::string moduleId, candidateHash;
    std::string candidateVersion = {};
    ApplyMode mode = ApplyMode::Reconcile;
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
    LifecycleRequest request;
};
} // namespace plugin_runtime::host
