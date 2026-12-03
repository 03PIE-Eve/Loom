/** @file management.hpp
 * @brief 声明 diagnostics/v1 只读快照和宿主诊断服务。
 */
#pragma once
#include <plugin_runtime/kernel.hpp>
#include <plugin_runtime/ui/pages.hpp>
#include <plugin_runtime/ui/commands.hpp>
#include <plugin_runtime/ui/notifications.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace plugin_runtime::ui {
namespace detail { struct DiagnosticsEndpoint; struct ContributionServices; }
/** @brief 手动停止/重试/加载操作实例；配置启停/协调操作目标路径。 */
enum class ManagementAction { Stop, Retry, Load, SetEnabled, Reconcile };
/** @brief 配置动作的历史值结果，不包含 Loader 类型或运行句柄。 */
enum class ConfigurationOutcome { Applied, Pending, Failed, Superseded, Cancelled };
/** @brief 管理器只观察此值回执，实际运行及保存由宿主会话负责。 */
struct ConfigurationActionReport {
    std::uint64_t revision = 0;
    ConfigurationOutcome outcome = ConfigurationOutcome::Failed;
    std::optional<ErrorInfo> error{};
};
/** @brief 配置路径是稳定身份；无实例和父禁用状态不伪造 Core 快照。 */
struct ManagedConfigurationEntry {
    std::string path, plugin;
    InstanceId instance;
    Epoch epoch = 0;
    InstanceState state = InstanceState::Pending;
    bool hasActual = false, enabled = true, effectiveEnabled = true;
    bool waitingForParent = false, busy = false, canSetEnabled = false, canReconcile = false;
    std::optional<ErrorInfo> error{};
    /** @brief 条目自己的规范 JSON 配置；不包含其他条目或插件对象。 */
    std::string configuration{};
};
/** @brief 配置期望、真实条目和保存状态的宿主值快照。 */
struct ConfigurationManagementSnapshot {
    std::uint64_t revision = 0;
    std::optional<std::uint64_t> persistedRevision{};
    bool open = false, dirty = false, writing = false;
    std::vector<ManagedConfigurationEntry> entries;
    std::optional<ErrorInfo> error{};
    std::vector<std::string> availablePlugins{};
    bool canEdit = false;
};
/** @brief 不含 Task 或闭包的操作记录；request 是管理请求号，operation 是内核真实操作号。 */
struct ManagementOperation {
    std::uint64_t request = 0;
    InstanceId instance;
    ManagementAction action = ManagementAction::Stop;
    OperationId operation;
    bool pending = true;
    bool deliveryBlocked = false;
    std::optional<StableReport> stable;
    std::optional<CleanupReport> cleanup;
    std::optional<ErrorInfo> error;
    /** @brief Load 的源实例；instance 在执行挂载后改为新身份，其他操作保持无效值。 */
    InstanceId previousInstance;
    /** @brief 配置请求保留路径及提交时基准修订，实例重建不改变动作归属。 */
    std::string configurationPath{};
    std::uint64_t expectedDesiredRevision = 0;
    std::optional<bool> desiredEnabled{};
    std::optional<ConfigurationActionReport> configurationResult{};
};
/** @brief 顶层实例及有界停止缓存的只读详情，不返回 Instance 或 Runtime 能力。 */
struct ManagedInstanceSnapshot {
    InstanceSnapshot instance;
    std::string name;
    std::vector<DependencySnapshot> dependencies;
    OperationId operation;
    std::optional<StableReport> stable;
    bool busy = false;
    bool canStop = false;
    bool canRetry = false;
    bool canLoad = false;
};
/** @brief 全部为宿主值数据；配置条目可包含子路径，模块账目仍待接入。 */
struct DiagnosticsSnapshot {
    bool managementOpen;
    KernelSnapshot kernel;
    std::vector<ManagedInstanceSnapshot> instances;
    std::vector<BindingSnapshot> bindings;
    std::vector<PageSnapshot> pages;
    std::vector<CommandSnapshot> commands;
    std::vector<NotificationSnapshot> notifications;
    std::vector<ManagementOperation> operations;
    std::optional<ConfigurationManagementSnapshot> configuration{};
    std::optional<ErrorInfo> configurationError{};
};
/** @brief diagnostics/v1 只读服务；不提供 Kernel、Instance、停止或重试能力。 */
class DiagnosticsService {
public:
    /** @brief owner 复制当前快照；绑定的 Kernel 过期时报错，不读取悬空宿主。 */
    Result<DiagnosticsSnapshot> snapshot() const;
private:
    friend struct detail::ContributionServices;
    /** @brief 外壳拥有后端，服务只借用弱控制块。 */
    explicit DiagnosticsService(std::weak_ptr<detail::DiagnosticsEndpoint> control) : control_(std::move(control)) {}
    std::weak_ptr<detail::DiagnosticsEndpoint> control_;
};
} // namespace plugin_runtime::ui
