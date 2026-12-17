/** @file diagnostics.hpp
 * @brief 受信宿主的运行日志桥接，插件不接触全树或原始错误。
 */
#pragma once
#include <plugin_runtime/kernel.hpp>

namespace plugin_runtime { struct ReplacementReport; }
namespace plugin_runtime::host {
/** @brief 配置回执可能仅有修订号。related 连接外层操作与内核换版操作。 */
enum class DiagnosticAction { Configuration, Installation, Replacement, Recovery, Uninstall, Enable, Disable, Recreate };

/** @brief 只包含已脱敏的日志文本和宿主输出所需的结构化索引。 */
struct DiagnosticRecord {
    OperationId operation;
    std::optional<ErrorCode> error;
    std::string text;
};

/** @brief 由工作台在 owner 线程持有；关闭内核后、停止调度器前等待 close。 */
class RuntimeDiagnostics final {
public:
    /** @brief 订阅与工作台同一内核，尚未挂接日志时有界暂存。 */
    RuntimeDiagnostics(std::shared_ptr<Kernel> kernel, std::shared_ptr<IScheduler> scheduler);
    RuntimeDiagnostics(const RuntimeDiagnostics&) = delete;
    RuntimeDiagnostics& operator=(const RuntimeDiagnostics&) = delete;
    /** @brief 传空暂停输出；恢复时刷出缓存并与实例树对账。 */
    void setSink(std::function<void(const DiagnosticRecord&)> sink);
    /** @brief 仅接收已有标识、修订和错误码，无自由格式输入。 */
    void receipt(DiagnosticAction action, OperationId operation, OperationId related = {}, ConfigRevision revision = 0,
                 std::optional<ErrorCode> error = {}, InstanceId instance = {}, bool retained = false) noexcept;
    /** @brief 按实际换版结果和已发布实例映射关联外层宿主操作，独立保留恢复与资源状态。 */
    void replacement(const ReplacementReport& report, OperationId related) noexcept;
    /** @brief 忽略快照游标以内的后续重复事件。 */
    Result<LifecycleSnapshot> resync();
    /** @brief 停止观察，等待订阅资源静止。 */
    Task<CleanupReport> close();

private:
    struct State;
    std::shared_ptr<State> state_;
    EffectScope scope_;
};
} // namespace plugin_runtime::host
