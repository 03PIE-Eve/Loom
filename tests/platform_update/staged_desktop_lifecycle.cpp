/** @file staged_desktop_lifecycle.cpp
 * @brief 真实预装插件退出与重挂的进程内集成验收。
 */
#include "staged_desktop_lifecycle.hpp"
#include "host_controls.hpp"
#include <QDebug>
#include <QElapsedTimer>
#include <QTest>
#include <stdexcept>
#ifdef Q_OS_WIN
#include "workspace_wake.hpp"
#include <QTemporaryDir>
#endif

namespace plugin_runtime::workbench {
namespace {
/** @brief 发布构建也必须检查验收条件。 */
void expect(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

/** @brief 读取宿主返回值，失败保留原始错误定位。 */
template<class T> T take(Result<T> result)
{
    if (!result.hasValue()) throw std::runtime_error(result.error().message);
    return std::move(result).value();
}

/** @brief 仅在测试中推进 Qt 队列，防止未完成的清理被当作成功。 */
void awaitRole(const Task<void>& task)
{
    QElapsedTimer timer;
    timer.start();
    while (!task.isReady() && timer.elapsed() < 8000) QTest::qWait(5);
    expect(task.isReady(), "Role change timed out.");
    const auto result = task.tryResult();
    if (!result->hasValue()) throw std::runtime_error(result->error().message);
}

/** @brief 独立撤销旧服务引用，在所有上层插件退出后验证后台任务并恢复桌面。 */
void exerciseRoleCycle(Workbench& host, const std::shared_ptr<std::optional<Context>>& context)
{
    const auto kernel = host.kernel;
    const auto session = host.session;
    const auto oldManager = host.extensionControls();
    const auto oldPages = take(kernel->services().find<ui::UiPagesService>({pagesService}));
    std::weak_ptr<DesktopView> original = host.desktop();
    Promise<void> gate;
    const auto delivered = gate.task().thenOn(host.scheduler, [context](const Result<void>& ready) {
        expect(ready.hasValue() && context->value().identity().hasValue(), "Background task lost its owner.");
    });
    const auto first = take(host.writeOutput("before logs detach"));
    const auto stopping = host.stopLogs();
    expect(!host.logsOnline() && !host.writeOutput("after sequence handoff").hasValue(),
           "Host retained the old sequence allocator while stopping logs.");
    const auto offline = take(host.desktop()->output()->write(context->value(), "test", "memory only"));
    awaitRole(stopping);
    expect(!host.logsOnline() && !host.writeOutput("must fail").hasValue() && !original.expired(),
           "Stopping logs destroyed the desktop or retained a writer.");
    awaitRole(host.resumeLogs());
    const auto resumed = take(host.writeOutput("after logs resume"));
    expect(first < offline && offline < resumed, "Log sequence regressed across archive handoff.");
    awaitRole(host.stopWorkspaceExtensions());
    expect(!host.extensionControls() && oldManager && !oldManager->list().hasValue() &&
           host.desktop() == original.lock(), "Stopping the manager retired the desktop or left a stale control active.");
    awaitRole(host.stopLogs());
    awaitRole(host.stopDesktop());
    expect(host.desktopDetached() && original.expired() && !host.desktop() &&
           !oldPages.withService([](ui::UiPagesService&) {}).hasValue(), "Detached desktop retained services.");
    expect(host.kernel == kernel && host.session == session && !take(session->snapshot()).closing,
           "Detaching the desktop closed the workspace.");
    HostControls controls(host, [] {}, [] {}, [] {});
    controls.background();
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        expect(controls.isVisible(), "Fallback recovery window is not visible.");
        const auto report = controls.findChild<QPlainTextEdit*>("WorkbenchHostReport");
        const auto cancel = controls.findChild<QPushButton*>("WorkbenchCancelPendingOperation");
        expect(report && report->toPlainText().contains(QString::number(module::ModuleManager::generationLimit)) &&
               report->toPlainText().contains(QString::number(take(kernel->snapshot()).limits.maximumInstances)) &&
               cancel && !cancel->isVisible() && !host.activeOperation() && !host.lifecycle()->cancel(OperationId{}).hasValue(),
               "Missing instance or module capacity or unexpected operation in the recovery window.");
        controls.close();
        expect(controls.isVisible(), "Closing the fallback removed the last recovery entry point.");
    }
    gate.resolve();
    awaitRole(delivered);
    awaitRole(host.resumeDesktop([] {}));
    controls.restored();
    expect(host.desktop() && host.desktop()->isVisible() && !host.logsOnline() && !host.extensionControls(),
           "The desktop required either the manager or the log service.");
    const auto restored = host.desktop();
    awaitRole(host.resumeWorkspaceExtensions());
    awaitRole(host.resumeLogs());
    expect(restored == host.desktop() && host.extensionControls() && host.extensionControls()->list().hasValue() &&
           !oldManager->list().hasValue() && host.writeOutput("desktop restored").hasValue(),
           "A service restart lost the desktop, failed to restore controls, or revived a stale handle.");
}
} // namespace

void exerciseDesktopLifecycle(Workbench& host)
{
#ifdef Q_OS_WIN
    QTemporaryDir scratch;
    expect(scratch.isValid(), "No directory for workspace wake test.");
    WorkspaceWake firstWake(scratch.path(), scratch.path());
    WorkspaceWake secondWake(scratch.path(), scratch.path());
    WorkspaceWake otherWake(scratch.path(), QDir(scratch.path()).filePath("other"));
    expect(firstWake.valid() && !firstWake.existing() && secondWake.existing() &&
           otherWake.valid() && !otherWake.existing(), "Workspace wake names collided.");
    Promise<void> awakened;
    firstWake.listen([awakened] { awakened.resolve(); });
    expect(secondWake.signal(), "Workspace wake signal failed.");
    awaitRole(awakened.task());
#endif
    const auto kernel = host.kernel;
    const auto session = host.session;
    const auto revision = take(session->snapshot()).coordinator.desiredRevision;
    const auto activations = std::make_shared<int>(0);
    const auto context = std::make_shared<std::optional<Context>>();
    const auto background = take(kernel->registerPlugin("test.background", [context, activations](Context owner) {
        ++*activations;
        context->emplace(owner);
        return completedTask();
    }));
    auto worker = take(kernel->mount(background));
    awaitRole(worker.ready());
    const auto before = take(worker.snapshot());
    constexpr int cycles = 100;
    for (int cycle = 1; cycle <= cycles; ++cycle) {
        exerciseRoleCycle(host, context);
        const auto after = take(worker.snapshot());
        expect(*activations == 1 && before.instance == after.instance && before.epoch == after.epoch &&
               after.state == InstanceState::Active, "An unrelated worker restarted during role changes.");
        expect(host.kernel == kernel && host.session == session &&
               take(session->snapshot()).coordinator.desiredRevision == revision,
               "The workbench recreated its session or applied its target twice.");
        if (cycle % 10 == 0) qInfo() << "Desktop lifecycle cycles completed" << cycle;
    }
}
} // namespace plugin_runtime::workbench
