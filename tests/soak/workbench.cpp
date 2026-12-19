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
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>
#include <QWidget>
#include <QPixmapCache>
#include <QFontDatabase>
#include <QPlainTextEdit>
#include <algorithm>
#ifndef NOMINMAX
#define NOMINMAX
#endif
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
        CHECK(timer.elapsed() < 15000);
        pump(5);
    }
    auto result = task.tryResult();
    if (!result->hasValue()) throw std::runtime_error(result->error().phase + " " + result->error().message);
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

/** @brief 每条回执独立刷出，不依赖工作台日志服务是否已经重挂。 */
void report(QJsonObject record)
{
    record.insert("pid", QCoreApplication::applicationPid());
    std::cout << QJsonDocument(record).toJson(QJsonDocument::Compact).toStdString() << std::endl;
    CHECK(std::cout.good());
}


QElapsedTimer clockRun;
int tick = 0;
QString arm;

/** @brief 读取独立进程和堆计数，不跨卸载持有控件、文档或角色引用。 */
void capture(const char* stage, QJsonObject row = {})
{
    const qint64 start = clockRun.elapsed();
    PROCESS_MEMORY_COUNTERS_EX mem{};
    auto handle = GetCurrentProcess();
    CHECK(GetProcessMemoryInfo(handle, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem), sizeof(mem)));
    const auto heap = loom_probe::heapSnapshot();
    CHECK(heap.value("status").toString() == "ok");
    int blocks = 0, chars = 0, undo = 0;
    for (auto* widget : QApplication::allWidgets()) {
        if (auto* edit = qobject_cast<QPlainTextEdit*>(widget)) {
            blocks += edit->blockCount();
            chars += edit->document()->characterCount();
            undo += edit->isUndoRedoEnabled();
        }
    }
    row.insert("arm", arm);
    row.insert("tick", tick);
    row.insert("stage", stage);
    row.insert("ms", start);
    row.insert("private", qint64(mem.PrivateUsage));
    row.insert("gdi", int(GetGuiResources(handle, GR_GDIOBJECTS)));
    row.insert("user", int(GetGuiResources(handle, GR_USEROBJECTS)));
    row.insert("heap", heap);
    row.insert("widgets", QApplication::allWidgets().size());
    row.insert("blocks", blocks);
    row.insert("chars", chars);
    row.insert("undo", undo);
    row.insert("samplingMs", clockRun.elapsed() - start);
    report(row);
}

/** @brief 一次只撤销一个角色。在离线窗口编辑原文档并提交唯一文件，恢复后复查原服务引用。 */
void cycle(Workbench& host, DocumentWork& work, int round, const QDir& workspace)
{
    const int index = (round - 1) % 3;
    const QString roles[] = {"desktop", "logs", "extensions"};
    const int slot = arm == "mixed" || arm == roles[index] ? index : -1;
    capture("before");
    if (slot == 0) {
        settle(host.stopDesktop());
        CHECK(host.desktopDetached() && !host.desktop());
    } else if (slot == 1) {
        settle(host.stopLogs());
        CHECK(!host.logsOnline() && !host.writeOutput("offline").hasValue());
    } else if (slot == 2) {
        settle(host.stopWorkspaceExtensions());
        CHECK(!host.extensionControls());
    }
    capture("offline");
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
    capture("resumed");
    work.original.withService([&](const auto& doc) { CHECK(doc.draft == work.expected); }).value();
}

/** @brief 固定预热和计量周期，按单调时钟绝对期限采样。短测单独标记，只验证三次轮换。 */
void exercise(Workbench& host, const QDir& workspace, bool quick)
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
    const int last = quick ? 60 : 300;
    const int period = quick ? 2200 : 60000;
    const int every = quick ? 1 : 10;
    clockRun.start();
    qint64 warm = 0;
    for (tick = 0; tick <= last; ++tick) {
        qint64 deadline = tick * period;
        // 强化档为整五小时。首末样本和预热分界给外部采样时钟留出余量。
        if (!quick && tick == 60) deadline += 1000;
        if (!quick && tick == last)
            deadline = std::max<qint64>(deadline, warm + (last - 60) * qint64(period) + 2000);
        while (clockRun.elapsed() < deadline) pump(static_cast<int>(std::max<qint64>(1, deadline - clockRun.elapsed())));
        const int round = tick % every == 0 ? tick / every : 0;
        if (round) cycle(host, work, round, workspace);
        else if (tick) work.edit();
        const auto sequence = host.writeOutput("soak minute " + std::to_string(tick)).value();
        pump(quick ? 500 : 2000);
        auto row = snapshot(host, *cursor);
        row.insert("tick", tick);
        row.insert("quick", quick);
        row.insert("round", round);
        row.insert("log", qint64(sequence));
        const auto draft = QByteArray::fromStdString(work.expected);
        row.insert("draft", QString::fromLatin1(QCryptographicHash::hash(draft, QCryptographicHash::Sha256).toHex()));
        const auto elapsed = clockRun.elapsed();
        if (tick == 60) warm = elapsed;
        row.insert("elapsedMs", elapsed);
        capture("settled", row);
    }
    tick = last;
    pump(quick ? 3000 : 60000);
    capture("idle");
    // 只在最后一次有效样本之后执行。生产路径不强制清全局缓存或压缩堆。
    QPixmapCache::clear();
    capture("pixmapClear");
    HEAP_OPTIMIZE_RESOURCES_INFORMATION optimization{HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION, 0};
    const bool ok = HeapSetInformation(GetProcessHeap(), HeapOptimizeResources,
        &optimization, sizeof(optimization)) != 0;
    const auto optimizedError = ok ? 0 : GetLastError();
    const auto largestFreeBlock = HeapCompact(GetProcessHeap(), 0);
    capture("trim", {{"optimized", ok}, {"optimizeError", qint64(optimizedError)},
                     {"largestFreeBlock", qint64(largestFreeBlock)}});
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
        CHECK(args.size() == 4 && app.platformName() == "windows" && sizeof(void*) == 8);
        arm = args[1];
        CHECK(arm == "mixed" || arm == "control" || arm == "desktop" || arm == "extensions" || arm == "logs");
        CHECK(args[3] == "quick" || args[3] == "matched");
        QStandardPaths::setTestModeEnabled(true);
        app.setApplicationName("Loom-Soak-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
        const QDir workspace(args[2]);
        CHECK(workspace.isAbsolute() && !workspace.exists() && QDir().mkdir(workspace.path()));
        {
            Workbench host(true);
            exercise(host, workspace, args[3] == "quick");
            settle(host.close());
            host.scheduler->close().value();
            CHECK(host.closePhase() == ClosePhase::Closed && !host.kernel && !host.session && !host.desktop() && !host.logsOnline());
        }
        pump(1000);
        capture("closed", {{"closed", true}});
        QPixmapCache::clear();
        capture("closedClear");
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
