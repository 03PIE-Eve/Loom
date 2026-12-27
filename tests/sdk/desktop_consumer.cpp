/** @file desktop_consumer.cpp
 * @brief 从已安装的 SDK 构建桌面消费端，验证真实工作台的选用、恢复和布局扩展。
 */
#include "workbench.hpp"
#include "../workbench_test_session.hpp"
#include "desktop_selection.hpp"
#include "desktop_text.hpp"
#include "product_profile.hpp"
#include <plugin_runtime/extensions/catalog.hpp>
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTest>
#include <QToolBar>
#include <QVariant>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#define NOMINMAX
#include <windows.h>

namespace {
/** @brief 将窗口或服务断言的失败原因保留到隔离进程的错误输出。 */
void check(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}
/** @brief 等待异步回执时继续处理 Qt 事件，超时后终止本次验收。 */
template<class T> auto settle(const plugin_runtime::Task<T>& task)
{
    QElapsedTimer time;
    time.start();
    while (!task.isReady() && time.elapsed() < 10000) QTest::qWait(5);
    check(task.isReady(), "Workbench task did not settle.");
    return task.tryResult();
}
/** @brief 失败时保留工作台返回的原始诊断。 */
template<class T> void require(const plugin_runtime::Result<T>& result)
{
    if (!result.hasValue()) throw std::runtime_error(result.error().message);
}
/** @brief 先确认桌面启动，再从受信管理入口审阅并安装扩展或核对重启后的选择。 */
void exercise(const QString& package, const QString& workspace, const QString& mode)
{
    using namespace plugin_runtime;
    using namespace plugin_runtime::workbench;
    const auto root = extensions::Catalog::defaultRoot();
    const auto profile = ProductProfile::read(QCoreApplication::applicationDirPath());
    require(profile);
    const auto& defaultDesktop = profile.value().plugin(ProductRole::Desktop).moduleId;
    DesktopSelection choice(root, defaultDesktop);
    if (mode == "unacknowledged") {
        require(choice.begin(false));
        check(choice.attemptedExternal(), "Expected a trial launch.");
        DesktopSelection concurrent(root, defaultDesktop);
        check(concurrent.begin(false).value() == defaultDesktop, "Concurrent process must use the bundled desktop.");
        check(!concurrent.request(defaultDesktop).hasValue(), "Live trial must retain selection.");
        std::_Exit(EXIT_SUCCESS); // Leave both the startup marker and on-disk PID lock like a crashed process.
    }
    const bool safe = mode == "safe" || mode == "no-logs" || mode == "layout";
    const bool bundled = safe || mode == "recovered";
    const bool rejected = mode == "incompatible";
    Workbench host(safe);
    try {
        auto opened = settle(host.open({}, workspace));
        if (rejected) {
            check(!opened->hasValue() && opened->error().phase == "WORKBENCH_SELECTED_DESKTOP_FAILED",
                  "An incompatible selected plugin must fail in the desktop phase.");
            require(host.selection().recover());
        } else {
            require(*opened);
            const auto applied = settle(host.applyInitial().settled);
            require(*applied);
            check(applied->value().outcome == loader::PlanOutcome::Applied && applied->value().errors.empty(),
                  "The desktop consumer's workspace did not apply.");
            auto view = host.desktop();
            check(bool(view), "Desktop provider did not expose its window.");
            if (qEnvironmentVariableIsSet("PLUGIN_RUNTIME_TEST_EDITED_DESKTOP_CATALOG")) {
                check(startupText("test.catalogOwner") == QStringLiteral("startup") &&
                      desktopText("test.catalogOwner") == QStringLiteral("desktop") &&
                      logText("test.catalogOwner") == QStringLiteral("runtime-logs") &&
                      workspaceText("test.catalogOwner") == QStringLiteral("workspace-extensions"),
                      "Each runtime component must resolve defaults from its own deployed catalog.");
            }
            bool closeRequested = false;
            require(view->onCloseRequested([&] { closeRequested = true; }));
            require(view->show());
            QTest::qWait(30);
            require(host.confirmDesktopStartup());
            check(view->isVisible(), "Desktop provider did not show its window.");
            if (mode == "install") {
                const auto controls = host.extensionControls();
                check(controls && controls->preview && controls->installReviewed && controls->apply,
                      "Workspace extension controls are unavailable.");
                const auto preview = settle(controls->preview(package));
                require(*preview);
                require(*settle(controls->installReviewed(preview->value())));
                require(*settle(controls->apply(ui::ExtensionAction::UseDesktop, preview->value().item.id, {}, {})));
                require(*settle(host.close()));
                require(host.scheduler->close());
                return;
            }
            if (mode == "no-logs")
                check(!host.writeOutput("archive must be absent").hasValue(), "Run Logs unexpectedly loaded.");
            if (mode == "layout") {
                const auto controls = host.extensionControls();
                const auto preview = settle(controls->preview(package));
                require(*preview);
                require(*settle(controls->installReviewed(preview->value())));
                require(*settle(controls->apply(ui::ExtensionAction::Enable, preview->value().item.id, {}, preview->value().sha256)));
                QTest::qWait(30);
            }
            if (!bundled || mode == "layout") {
                QWidget* window = nullptr;
                for (auto top : QApplication::topLevelWidgets())
                    if (top->isVisible() && top->objectName() == "WorkshopDesktop") window = top;
                check(window != nullptr, "The third-party top-level window was not shown.");
                if (!bundled) {
                    check(GetModuleHandleW(L"plugin_runtime_desktop.dll") == nullptr, "Default desktop was loaded alongside the selected provider.");
                    check(window->property("WorkspaceLabel").toString() == QDir(workspace).dirName(),
                          "Desktop bootstrap did not supply the selected workspace name.");
                    const auto status = host.kernel->services().find<ui::StatusBarServiceV1>({ui::statusBarServiceKey});
                    check(!status.hasValue() && status.error().code == ErrorCode::DependencyMissing,
                          "Status bar contributions are an optional desktop capability.");
                    require(view->output()->snapshot());
                    window->close();
                    check(closeRequested, "Desktop window did not request host shutdown.");
                } else {
                    check(window->findChild<QWidget*>("WorkbenchHostPanel"), "Shared diagnostics missing from the layout.");
                    auto bar = window->findChild<QToolBar*>();
                    check(bar != nullptr, "Layout navigation was not built.");
                    bool visitedExtensions = false;
                    for (auto action : bar->actions()) {
                        const bool extensions = action->text() == "Extensions";
                        if (extensions) {
                            auto settings = window->findChild<QAction*>("PluginRuntimeOpenSettings");
                            check(settings != nullptr, "Settings route missing.");
                            settings->trigger();
                            QApplication::processEvents();
                            auto page = window->findChild<QWidget*>("PluginRuntimeSettingsPage");
                            check(page && page->isVisible(), "Layout did not leave home for settings.");
                        }
                        action->trigger();
                        QApplication::processEvents();
                        if (extensions) {
                            auto home = window->findChild<QWidget*>("PluginRuntimeWelcomePage");
                            check(home && home->isVisible(), "Layout extension action did not return to home.");
                            const auto icons = home->findChildren<QAbstractButton*>("PluginRuntimeAppIcon");
                            check(std::any_of(icons.cbegin(), icons.cend(), [&](const auto* icon) {
                                return icon->isVisible() && icon->property("PluginRuntimeExtensionId").toString() == defaultDesktop;
                            }), "The installed desktop icon is missing from the extension grid.");
                            visitedExtensions = true;
                        }
                        if (action->text() == "Commands") {
                            auto panel = window->findChild<QWidget*>("PluginRuntimeCommandPanel");
                            check(panel && panel->isVisible(), "Platform command navigation failed.");
                        }
                    }
                    check(visitedExtensions, "Layout extension action missing.");
                }
            }
            if (mode == "recovered")
                check(choice.requested().value() == defaultDesktop, "Crash recovery must persist the bundled desktop.");
            if (mode == "safe")
                check(choice.requested().value() != defaultDesktop, "Safe launch discarded the stored desktop.");
        }
    } catch (...) {
        (void)settle(host.close());
        (void)host.scheduler->close();
        throw;
    }
    require(*settle(host.close()));
    require(host.scheduler->close());
}
}
/** @brief 为每个工作区隔离偏好和应用标识，避免影响用户桌面。 */
int main(int argc, char** argv)
{
    if (const auto status = plugin_runtime::test::isolatedWorkbenchSession(argc, argv)) return *status;
    QApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 4) return 1;
    QStandardPaths::setTestModeEnabled(true);
    const auto id = QFileInfo(QFileInfo(args[2]).absolutePath()).fileName();
    app.setApplicationName("PluginRuntimeDesktopConsumer-" + id);
    try {
        exercise(args[1], args[2], args[3]);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
