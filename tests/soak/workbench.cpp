/** @file workbench.cpp
 * @brief 在一次真实工作台会话中轮换预装角色，向外部监测进程交付分钟快照、导出和关闭回执。
 */
#include "workbench.hpp"
#include <plugin_runtime/module/manager.hpp>
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>
#include <QWidget>
#include <QPixmapCache>
#include <QFontDatabase>
#include <algorithm>
#include <windows.h>
#include <psapi.h>
#include "heap_snapshot.hpp"
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "user32.lib")
#include <iostream>
#include <stdexcept>
#include <string>

#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)
#include "../host/continuity/document_work.hpp"

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::workbench;
using testing::continuity::DocumentWork;

/** @brief 交还 Qt 事件循环，使后台服务、计时器和延迟销毁继续推进。 */
void pump(int milliseconds)
{
    QEventLoop loop;
    QTimer::singleShot(milliseconds, Qt::PreciseTimer, &loop, &QEventLoop::quit);
    loop.exec();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

/** @brief 超时或失败直接令本轮作废，不把未确认的操作当作成功。 */
template<class T> typename Task<T>::Snapshot settle(const Task<T>& task)
{
    QElapsedTimer timer;
    timer.start();
    while (!task.isReady()) {
        // 仅 UST 分配栈定位进程允许慢速跟踪，此结果不用于任何计时验收。
        CHECK(timer.elapsed() < 120000);
        pump(5);
    }
    auto result = task.tryResult();
    CHECK(result->hasValue());
    return result;
}

/** @brief 仅读取应用对象树和顶层窗口树，重叠节点按对象地址去重。 */
int objectCount()
{
    QSet<QObject*> objects;
    const auto collect = [&](QObject* root) {
        objects.insert(root);
        for (auto* item : root->findChildren<QObject*>()) objects.insert(item);
    };
    collect(qApp);
    for (auto* window : QApplication::topLevelWidgets()) collect(window);
    return objects.size();
}

/** @brief 记录真正激活的实例与模块，拒绝未确认清理、隔离、回调缺口和目录失败。 */
QJsonObject snapshot(Workbench& host, std::uint64_t cursor)
{
    CHECK(host.desktop() && host.desktop()->isVisible() && host.logsOnline() && host.extensionControls());
    CHECK(host.extensionControls()->list().hasValue() && !host.activeOperation());
    const auto state = host.kernel->snapshot().value();
    const auto events = host.kernel->lifecycleSnapshot().value();
    CHECK(!state.closing && !state.deliveryBlocked && !events.observerFailures && !events.lostThrough);
    CHECK(events.cursor == cursor && !host.session->snapshot().value().closing);
    QJsonObject instances;
    qint64 leases = 0;
    for (const auto& item : state.instances) {
        CHECK(item.state == InstanceState::Active && !item.deliveryBlocked && !item.failure && !item.quarantined);
        const auto found = std::find_if(state.names.begin(), state.names.end(), [&](const auto& name) {
            return name.id == item.runtime;
        });
        CHECK(found != state.names.end());
        const auto key = QString::fromStdString(found->name);
        CHECK(!instances.contains(key));
        instances.insert(key, QJsonArray{qint64(item.instance.value()), qint64(item.epoch)});
        leases += qint64(item.committedLeases);
    }
    QJsonObject modules;
    for (const auto& item : module::ModuleManager().snapshot().value()) {
        CHECK(item.nativeMapped && !item.failure && !item.businessFailure && !item.unloadFailure);
        const auto id = QString::fromStdString(item.manifest.moduleId);
        CHECK(!modules.contains(id));
        modules.insert(id, QJsonArray{qint64(item.generation.value()), QString::fromStdString(item.manifest.sha256)});
    }
    return {{"instances", instances}, {"modules", modules}, {"cursor", qint64(cursor)},
            {"leases", leases}, {"bindings", qint64(events.bindings.size())},
            {"windows", QApplication::topLevelWidgets().size()}, {"objects", objectCount()}};
}

/** @brief 在独立 Windows 探针的桌面离线窗口采集用户堆分配栈。 */
void measure(const QDir& workspace, int round)
{
    if (round != 1 && round != 4 && round != 8) return;
    pump(400);
    const auto app = qEnvironmentVariable("LOOM_UMDH");
    const auto target = QDir::toNativeSeparators(workspace.filePath(QStringLiteral("heap%1.txt").arg(round)));
    const auto pid = QStringLiteral("-p:%1").arg(QCoreApplication::applicationPid());
    CHECK(QProcess::execute(app, QStringList{pid, "-f:" + target}) == 0);
    CHECK(QFileInfo(target).size()>1024);
}

/** @brief 一次只撤销一个角色。在离线窗口编辑原文档并提交唯一文件，恢复后复查原服务引用。 */
void cycle(Workbench& host, DocumentWork& work, int round, const QDir& workspace, int slot)
{
    if (slot == 0) {
        settle(host.stopDesktop());
        CHECK(host.desktopDetached() && !host.desktop());
        measure(workspace, round);
    } else if (slot == 1) {
        settle(host.stopLogs());
        CHECK(!host.logsOnline() && !host.writeOutput("offline").hasValue());
    } else if (slot == 2) {
        settle(host.stopWorkspaceExtensions());
        CHECK(!host.extensionControls());
        measure(workspace, round);
    }
    work.edit();
    const auto path = workspace.filePath(QStringLiteral("export-%1.txt").arg(round));
    CHECK(!QFile::exists(path));
    work.original.withService([&](const auto& document) {
        CHECK(document.draft == work.expected);
        const auto bytes = QByteArray::fromStdString(document.draft);
        QSaveFile file(path);
        file.setDirectWriteFallback(false);
        CHECK(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit());
    }).value();
    if (slot == 0) settle(host.resumeDesktop([] {}));
    else if (slot == 1) settle(host.resumeLogs());
    else if (slot == 2) settle(host.resumeWorkspaceExtensions());
    work.original.withService([&](const auto& doc) { CHECK(doc.draft == work.expected); }).value();
}

/** @brief 每条回执独立刷出，不依赖工作台日志服务是否已经重挂。 */
void report(QJsonObject record)
{
    record.insert("pid", QCoreApplication::applicationPid());
    std::cout << QJsonDocument(record).toJson(QJsonDocument::Compact).toStdString() << std::endl;
    CHECK(std::cout.good());
}

/** @brief 固定预热和计量周期，按单调时钟绝对期限采样。短测单独标记，只验证三次轮换。 */
void exercise(Workbench& host, const QDir& workspace, const QString& arm)
{
    settle(host.open(std::nullopt, workspace.path()));
    CHECK(host.desktop() && !host.workspaceOpeningError());
    host.showDesktop([] {}).value();
    host.confirmDesktopStartup().value();
    const auto initial = settle(host.applyInitial().settled);
    CHECK(initial->value().outcome == loader::PlanOutcome::Applied && initial->value().errors.empty());
    host.confirmBundledStartup().value();
    auto work = DocumentWork::start(*host.kernel, [](const auto& task) { return settle(task); });
    EffectScope observer(host.scheduler);
    auto cursor = std::make_shared<std::uint64_t>(host.kernel->lifecycleSnapshot().value().cursor);
    host.kernel->observeLifecycle(observer, [cursor](const LifecycleBatch& batch) {
        CHECK(batch.lostThrough == 0);
        for (const auto& entry : batch.events) {
            if (entry.sequence > *cursor) CHECK(entry.sequence == ++*cursor);
        }
    }).value();
    // 仅做短时归因对照。所有组都编辑并导出，每组新的宿主和工作区，无长稳档标记。
    const int slot = arm.startsWith("desktop") ? 0 : arm == "logs" ? 1 : arm == "extensions" ? 2 : 3;
    QElapsedTimer clock;
    clock.start();
    for (int tick = 0; tick <= 8; ++tick) {
        if (tick) cycle(host, work, tick, workspace, slot);
        if (tick && arm == "font-only") QFontDatabase::addApplicationFont(":/include/Font/WorkbenchSymbols.ttf");
        host.writeOutput("diagnostic " + std::to_string(tick)).value();
        pump(600);
        for (int pass = 0; pass < (tick == 8 ? 2 : 1); ++pass) {
            if (pass) pump(1000);
            if (arm == "desktop-clear") QPixmapCache::clear();
            auto row = snapshot(host, *cursor);
            QJsonArray fonts;
            for (int id = 0; id < 128; ++id) {
                const auto names = QFontDatabase::applicationFontFamilies(id);
                if (!names.isEmpty()) fonts.append(QJsonArray{id, names.join(",")});
            }
            row.insert("fonts", fonts);
            row.insert("arm", arm);
            row.insert("tick", tick);
            row.insert("rest", pass);
            row.insert("widgets", QApplication::allWidgets().size());
            row.insert("elapsedMs", clock.elapsed());
            PROCESS_MEMORY_COUNTERS_EX mem{};
            auto handle = GetCurrentProcess();
            CHECK(GetProcessMemoryInfo(handle, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem), sizeof(mem)));
            row.insert("privateBytes", qint64(mem.PrivateUsage));
            row.insert("gdi", int(GetGuiResources(handle, GR_GDIOBJECTS)));
            row.insert("user", int(GetGuiResources(handle, GR_USEROBJECTS)));
            row.insert("heap", loom_probe::heapSnapshot());
            report(row);
        }
    }
    CHECK(work.finish.resolve());
    settle(work.job);
    CHECK(settle(observer.close())->value().quiescent);
}
} // namespace

/** @brief 只在新建工作区启动。关闭确认必须先于最终报告，退出码由独立进程核验。 */
int main(int argc, char** argv)
{
    try {
        QApplication app(argc, argv);
        app.setQuitOnLastWindowClosed(false);
        const auto args = app.arguments();
        CHECK(args.size() == 3 && app.platformName() == "windows" && sizeof(void*) == 8);
        const auto arm = args[1];
        CHECK(arm == "desktop" || arm == "logs" || arm == "extensions" || arm == "control" || arm == "desktop-clear" || arm == "font-only");
        QStandardPaths::setTestModeEnabled(true);
        app.setApplicationName("Loom-Soak-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
        const QDir workspace(args[2]);
        CHECK(workspace.isAbsolute() && !workspace.exists() && QDir().mkdir(workspace.path()));
        Workbench host(true);
        exercise(host, workspace, arm);
        settle(host.close());
        host.scheduler->close().value();
        CHECK(host.closePhase() == ClosePhase::Closed && !host.kernel && !host.session && !host.desktop() && !host.logsOnline());
        report({{"closed", true}, {"arm", arm}});
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
