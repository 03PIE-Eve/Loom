/** @file workbench.hpp
 * @brief 组装初始插件与工作区。启动器持有运行结束回执所需的日志写入句柄。
 */
#pragma once
#include "desktop_contract.hpp"
#include "desktop_selection.hpp"
#include "desktop_text.hpp"
#include "bundle_overlays.hpp"
#include <plugin_runtime/extensions/catalog.hpp>
#include <QString>
#include <optional>

namespace plugin_runtime::loader::detail { class SessionClosePreparation; }

namespace plugin_runtime::workbench {
struct PlatformUpdateSetup;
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
    Result<void> captureLogOwner();
    void openServices(const std::optional<QString>& manifest, const QString& workspace,
                      extensions::Package logs, const QVector<extensions::Package>& selected, Promise<void> ready);
    Instance mountProductService(const extensions::Package& package, const ProductPlugin& slot,
                                 module::QtPlugin contract, RuntimeId& runtimeId);
    Task<void> mountWorkspaceExtensions();
    void openDesktop(const std::optional<QString>& manifest, const QString& workspace, Promise<void> ready);
    void openWorkspace(const std::optional<QString>& manifest, const QString& workspace);
    /** @brief 停止接收宿主操作，包括可撤销的保存准备期。 */
    bool closing() const { return closePhase_ != ClosePhase::Open; }
    void finishClosePreparation();
    void cancelClosePreparation(ErrorInfo error);
    void closeConsumers();
    void closeDesktop();
    void closeKernel();
    void failCleanup(ErrorInfo error, const char* phase);
    std::shared_ptr<DesktopBootstrap> bootstrap_;
    RealmMap workbenchServices_;
    RuntimeId logRuntime_;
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
    QVector<extensions::Package> bundled_;
    std::vector<ProviderHandle> providers_;
    std::string initial_;
    Promise<void> closed_;
    std::unique_ptr<loader::detail::SessionClosePreparation> closePreparation_;
    QString failedBundleModule_;
    StartupFailure startupFailure_ = StartupFailure::None;
    bool desktopConfirmed_ = false;
    ClosePhase closePhase_ = ClosePhase::Open;
};
} // namespace plugin_runtime::workbench
