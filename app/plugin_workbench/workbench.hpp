/** @file workbench.hpp
 * @brief 组装初始插件与工作区。启动器持有运行结束回执所需的日志写入句柄。
 */
#pragma once
#include "desktop_contract.hpp"
#include "lifecycle_types.hpp"
#include "desktop_selection.hpp"
#include "desktop_text.hpp"
#include "bundle_overlays.hpp"
#include <plugin_runtime/extensions/catalog.hpp>
#include <QString>
#include <optional>

namespace plugin_runtime::host { class RuntimeDiagnostics; }
namespace plugin_runtime::loader::detail { class SessionClosePreparation; }

namespace plugin_runtime::workbench {
struct PlatformUpdateSetup;
class DesktopExtensions;
class HostWorkspace;
class WorkspaceAccess;
struct WorkspacePolicy;
/** @brief 保存准备可撤回，进入排空后仅等待资源清理结果。 */
enum class ClosePhase { Open, Preparing, Draining, Closed };
/** @brief 保留启动失败归属，回退决策独立于诊断字符串。 */
enum class StartupFailure { None, Bundle, SelectedDesktop };
class Workbench final {
public:
    explicit Workbench(bool safeDesktop = false, BundleLaunch launch = BundleLaunch::Trial);
    ~Workbench();
    DesktopSelection& selection() { return selection_; }
    std::shared_ptr<ui::ExtensionControls> extensionControls() const;
    std::function<void()> restartRequested;
    std::function<Result<void>(const PlatformUpdateSetup&)> installPlatformUpdate;
    std::function<QString()> platformUpdateResult;
    /** @brief 应用线程装配选中的桌面及工作区会话。 */
    Task<void> open(const std::optional<QString>& manifestPath, const QString& workspaceDir);
    /** @brief 工作区恢复时保留真实读取或校验失败，由启动器决定如何展示。 */
    const std::optional<ErrorInfo>& workspaceOpeningError() const { return workspaceOpeningError_; }
    /** @brief 在有效工作区绑定后安装关闭回调并显示选定桌面。 */
    Result<void> showDesktop(std::function<void()> closeRequested);
    Result<void> confirmDesktopStartup();
    /** @brief 保存已接受目标后只停止桌面，保留已静止的实例作为重挂依据。 */
    Task<void> stopDesktop();
    /** @brief 重挂同一桌面并绑定当前会话，不再应用启动配置。 */
    Task<void> resumeDesktop(std::function<void()> closeRequested);
    /** @brief 停止日志写入并收尾当前归档，桌面退回内存记录。 */
    Task<void> stopLogs();
    /** @brief 从已确认的同一运行定义建立新归档，恢复桌面订阅。 */
    Task<void> resumeLogs();
    /** @brief 仅供本进程可信装配端查询工作区操作，所有权由工作台保留。 */
    WorkspaceAccess* lifecycle() const;
    /** @brief 最小宿主独立于管理器展示活动操作。 */
    std::optional<host::OperationSnapshot> activeOperation() const;
    /** @brief 是否可从托盘发起桌面恢复。 */
    bool desktopDetached() const { return desktopDetached_; }
    /** @brief 日志当前是否有可写入口。 */
    bool logsOnline() const { return bool(runLog_); }
    /** @brief 仅停用扩展管理器，保持现有工作区和业务实例。 */
    Task<void> stopWorkspaceExtensions();
    /** @brief 复用已登记的管理器，将新代绑定到当前工作区。 */
    Task<void> resumeWorkspaceExtensions();
    ErrorInfo desktopStartupError(ErrorInfo error);
    loader::AcceptedTarget applyInitial();
    BundleLaunch selectedBundles() const { return overlays_.selected(); }
    StartupFailure startupFailure() const { return startupFailure_; }
    bool failedBundle() const { return startupFailure_ == StartupFailure::Bundle; }
    bool failedBundleIdentified() const { return !failedBundleModule_.isEmpty(); }
    Result<void> confirmBundledStartup();
    Result<bool> rejectBundledStartup() { return overlays_.reject(failedBundleModule_); }
    /** @brief owner 固定配置修订并等待全部资源清理，同一次关闭共享回执。 */
    Task<void> close();
    /** @brief owner 查询关闭阶段。失败后回到 Open 表示窗口可用于处理后重试。 */
    ClosePhase closePhase() const { return closePhase_; }
    std::shared_ptr<DesktopView> desktop() const { return bootstrap_->window.lock(); }
    Result<std::uint64_t> writeOutput(std::string text, ui::OutputLevel level = ui::OutputLevel::Info,
                                      ui::OutputDiagnostic diagnostic = {}) const;
    std::shared_ptr<qt::QtScheduler> scheduler;
    std::shared_ptr<Kernel> kernel;
    std::shared_ptr<loader::ConfigurationSession> session;
private:
    /** @brief 管理器变更时撤销旧控制入口，通知已绑定桌面。 */
    void updateExtensions(ExtensionControlsHandle controls);
    Result<void> captureLogOwner();
    /** @brief 变更和内部复核共用工作台就绪检查，角色切换须另行排除活动的工作区任务。 */
    Result<void> checkChangeReadiness() const;
    /** @brief 桌面和日志通过相同的宿主操作门禁，关闭等待已进入的操作。 */
    Result<void> checkRoleChange() const;
    /** @brief 完成当前操作后再开始全局关闭的保存阶段。 */
    void prepareClose();
    void openServices(const std::optional<QString>& manifest, const QString& workspace,
                      extensions::Package logs, const QVector<extensions::Package>& selected, Promise<void> ready);
    Instance mountProductService(const extensions::Package& package, const ProductPlugin& slot,
                                 module::QtPlugin contract, RuntimeId& runtimeId);
    /** @brief 首次登记扩展管理器和宿主操作端口。 */
    Task<void> mountWorkspaceExtensions();
    /** @brief 把换版、桌面选择、删除数据和宿主关闭屏障装配到当前工作区。 */
    WorkspacePolicy workspacePolicy();
    /** @brief 启动与恢复共用同一工作区，只向桌面提供当前配置和实际运行身份。 */
    Result<void> bindDesktopWorkspace();
    /** @brief 只为交互层打开桌面，初次装配工作区已由宿主完成。 */
    void openDesktop(const QString& workspace, Promise<void> ready);
    void openWorkspace(const std::optional<QString>& manifest, const QString& workspace);
    /** @brief 停止接收宿主操作，包括可撤销的保存准备期。 */
    bool closing() const { return closePhase_ != ClosePhase::Open; }
    void finishClosePreparation();
    void cancelClosePreparation(ErrorInfo error);
    void closeConsumers();
    void closeDesktop();
    void closeKernel();
    void finishKernelClose();
    void failCleanup(ErrorInfo error, const char* phase);
    std::shared_ptr<host::RuntimeDiagnostics> diagnostics_;
    std::shared_ptr<DesktopBootstrap> bootstrap_;
    std::shared_ptr<DesktopExtensions> desktopExtensions_;
    std::optional<Task<void>> roleChange_;
    RealmMap workbenchServices_;
    RuntimeId logRuntime_;
    std::optional<Instance> logInstance_;
    std::shared_ptr<DesktopRunLogOwner> runLog_;
    RuntimeId desktopRuntime_;
    std::optional<Instance> desktopInstance_;
    std::optional<extensions::Package> activeDesktop_;
    std::unique_ptr<detail::DesktopMessageTranslator> translator_;
    DesktopSelection selection_;
    bool safeDesktop_;
    BundleLaunch bundleLaunch_;
    BundleOverlays overlays_;
    std::optional<ProductProfile> profile_;
    std::optional<ErrorInfo> defaultDesktopError_;
    std::optional<ErrorInfo> workspaceOpeningError_;
    RuntimeId extensionsRuntime_;
    std::optional<Instance> extensionsInstance_;
    std::shared_ptr<extensions::Catalog> catalog_;
    std::shared_ptr<HostWorkspace> workspace_;
    extensions::Language activeLanguage_;
    QVector<extensions::Package> bundled_;
    std::vector<ProviderHandle> providers_;
    std::string initial_;
    Promise<void> closed_;
    std::unique_ptr<loader::detail::SessionClosePreparation> closePreparation_;
    QString failedBundleModule_;
    StartupFailure startupFailure_ = StartupFailure::None;
    bool desktopConfirmed_ = false;
    bool desktopDetached_ = false;
    bool initialApplied_ = false;
    ClosePhase closePhase_ = ClosePhase::Open;
};
} // namespace plugin_runtime::workbench
