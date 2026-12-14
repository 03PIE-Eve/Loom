#pragma once
#include <plugin_runtime/desktop/layout_service.hpp>
#include <plugin_runtime/ui/status_bar.hpp>
#include <plugin_runtime/ui/start_page.hpp>
#include <memory>

namespace plugin_runtime::ui { struct ExtensionControls; }
namespace plugin_runtime::workbench {
inline constexpr char schedulerService[] = "qt.scheduler";
inline constexpr char pagesService[] = "ui.pages";
inline constexpr char commandsService[] = "ui.commands";
inline constexpr char outputService[] = "ui.output";
inline constexpr char notificationsService[] = "ui.notifications";
inline constexpr auto& statusBarService = ui::statusBarServiceKey;
inline constexpr auto& startPageService = ui::startPageServiceKey;
inline constexpr char extensionsService[] = "workspace.extensions.v2";
using ExtensionControlsHandle = std::shared_ptr<ui::ExtensionControls>;
}
