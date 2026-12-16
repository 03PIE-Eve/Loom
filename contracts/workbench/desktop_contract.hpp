/** @file desktop_contract.hpp
 * @brief 启动器与桌面提供者之间的进程内装配契约。
 */
#pragma once
#include "desktop_run_log.hpp"
#include "desktop_archive.hpp"
#include "workbench_service_keys.hpp"
#include <plugin_runtime/desktop/layout.hpp>
#include <plugin_runtime/loader/session.hpp>
#include <plugin_runtime/module/qt_module.hpp>
#include <plugin_runtime/qt/scheduler.hpp>
#include <plugin_runtime/ui/extensions.hpp>
#include <plugin_runtime/ui/management.hpp>
#include <QJsonObject>
#include <QString>

namespace plugin_runtime::workbench {
inline constexpr char desktopBootstrapKey[] = "workbench.host.desktop.v7";
class WorkspaceExtensionSession;

/** @brief 仅宿主持有弱入口。窗口、配置页和全部 Qt 回调由桌面实例与页面 effect 托管。 */
class DesktopView {
public:
    virtual ~DesktopView() = default;
    virtual Result<void> show() = 0;
    virtual bool isVisible() const = 0;
    virtual Result<void> cancelCloseRequest() = 0;
    virtual Result<void> onCloseRequested(std::function<void()> callback) = 0;
    virtual Result<void> refresh() = 0;
    /** @brief 在撤下窗口前检查编辑草稿和不可中断交互，失败时保持原桌面。 */
    virtual Result<void> checkDetach() const { return Result<void>::success(); }
    virtual std::shared_ptr<ui::DiagnosticsService> diagnostics() const = 0;
    virtual std::shared_ptr<ui::UiPagesService> pages() const = 0;
    virtual std::shared_ptr<ui::OutputService> output() const = 0;
    virtual Result<void> showOutputEvent(std::uint64_t sequence, QWidget* origin) = 0;
    /** @brief 空句柄撤销归档，未提供归档界面的第三方桌面可忽略。 */
    virtual Result<void> setArchive(const ui::detail::DesktopArchiveHandle&) { return Result<void>::success(); }
    virtual Result<void> bindWorkspace(const std::shared_ptr<Kernel>& kernel,
        const std::shared_ptr<loader::ConfigurationSession>& session, std::string initial,
        std::vector<RuntimeId> protectedRuntimes) = 0;
};

/** @brief 跨桌面实例复用启动数据和可撤销服务入口。 */
struct DesktopBootstrap {
    std::string preferencesFile;
    QString workspaceLabel;
    QJsonObject translations;
    std::weak_ptr<DesktopView> window;
    /** @brief 宿主只转发当前提供者的调用，管理器和日志分别允许缺失。 */
    ExtensionControlsHandle extensions;
    std::function<Result<ServiceRef<WorkspaceExtensionSession>>()> extensionSession;
    std::weak_ptr<ui::detail::DesktopArchive> archive;
};

inline module::QtPlugin desktopContract()
{
    return {desktopId, {ServiceRequirement::of<DesktopBootstrap>({desktopBootstrapKey}),
                        ServiceRequirement::of<std::shared_ptr<qt::QtScheduler>>({schedulerService})},
        {ServiceOutput::of<ui::UiPagesService>({pagesService}),
         ServiceOutput::of<ui::CommandService>({commandsService}),
         ServiceOutput::of<ui::OutputService>({outputService}),
         ServiceOutput::of<ui::NotificationService>({notificationsService}),
         ServiceOutput::of<ui::StatusBarServiceV1>({statusBarService}, false),
         ServiceOutput::of<ui::StartPageServiceV1>({startPageService}, false),
         ServiceOutput::of<desktop::LayoutServiceV1>({desktop::layoutService}, false)}};
}

}
