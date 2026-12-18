/** @file staged_desktop_lifecycle.cpp
 * @brief 真实预装插件退出与重挂的进程内集成验收。
 */
#include "staged_desktop_lifecycle.hpp"
#include "host_controls.hpp"
#include <QCoreApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QTest>
#include <algorithm>
#include <iostream>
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
template<class T> void awaitRole(const Task<T>& task)
{
    QElapsedTimer timer;
    timer.start();
    while (!task.isReady() && timer.elapsed() < 8000) QTest::qWait(5);
    expect(task.isReady(), "Role change timed out.");
    const auto result = task.tryResult();
    if (!result->hasValue()) throw std::runtime_error(result->error().message);
}

/** @brief 在日志离线期间等待并恢复，重挂后由真实桌面验证序号、事件及脱敏。 */
void exerciseOfflineDiagnostics(Workbench& host)
{
    awaitRole(host.stopLogs());
    auto calls = std::make_shared<int>(0);
    const auto runtime = take(host.kernel->registerPlugin("test.diagnostics", [calls](Context) {
        ++*calls;
        return completedTask();
    }, {ServiceRequirement::of<int>({"test.private.provider"})}));
    auto reader = take(host.kernel->mount(runtime, "PRIVATE_TOKEN_AND_BODY"));
    const auto waiting = take(reader.operation());
    awaitRole(waiting.target);
    expect(*calls == 0 && waiting.target.tryResult()->value().outcome == StableOutcome::PendingMissingDependency,
           "Missing dependency did not block activation.");
    auto source = take(host.kernel->services().stage({"test.private.provider"}, std::make_shared<int>(1)));
    expect(source.publish().hasValue(), "Unable to publish diagnostics fixture.");
    awaitRole(reader.ready());
    const auto active = take(reader.operation());
    awaitRole(host.resumeLogs());
    const auto rows = take(host.desktop()->output()->snapshot());
    const auto instance = " instance=" + std::to_string(active.instance.value()) + " ";
    std::uint64_t marker = 0, pending = 0, recovered = 0, snapshot = 0;
    for (const auto& row : rows) {
        if (row.text == "WORKBENCH_LOGS_RESUMED") marker = row.sequence;
        if (row.text.rfind("runtime ", 0) != 0) continue;
        expect(row.text.find("PRIVATE_TOKEN_AND_BODY") == std::string::npos &&
               row.text.find("test.private.provider") == std::string::npos, "Private runtime input reached the log.");
        if (row.text.rfind("runtime snapshot ", 0) == 0) snapshot = row.sequence;
        if (row.text.find(instance) == std::string::npos) continue;
        if (row.text.rfind("runtime event=Waiting ", 0) == 0 &&
            row.text.find(" operation=" + std::to_string(waiting.id.value()) + " ") != std::string::npos &&
            row.text.find("error=DependencyMissing") != std::string::npos) pending = row.sequence;
        if (row.text.rfind("runtime event=Activated ", 0) == 0 &&
            row.text.find(" operation=" + std::to_string(active.id.value()) + " ") != std::string::npos)
            recovered = row.sequence;
    }
    expect(marker && marker < pending && pending < recovered && recovered < snapshot && *calls == 1,
           "Log resume did not preserve the ordered diagnostics or replayed work.");
    const auto cursor = take(host.kernel->lifecycleSnapshot()).cursor;
    QTest::qWait(10);
    expect(cursor == take(host.kernel->lifecycleSnapshot()).cursor && *calls == 1, "Diagnostics produced lifecycle events.");
    const auto stopped = reader.stop();
    awaitRole(stopped);
    expect(stopped.tryResult()->value().quiescent && source.retire().hasValue() && source.release().hasValue(),
           "Diagnostics fixture retained a resource.");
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
           !oldManager->list().hasValue() && !oldPages.withService([](ui::UiPagesService&) {}).hasValue() &&
           host.writeOutput("desktop restored").hasValue(),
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
    exerciseOfflineDiagnostics(host);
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
    std::cout << "M3-06 roles pid=" << QCoreApplication::applicationPid() << " cycles=" << cycles
              << " worker=" << before.instance.value() << "/" << before.epoch << " activations=" << *activations
              << " revision=" << revision << '\n';
}
} // namespace plugin_runtime::workbench
