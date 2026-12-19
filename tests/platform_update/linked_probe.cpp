/** @file linked_probe.cpp
 * @brief 用正式配套包验证重开工作区后的联装与引用清理。仅在一次性测试档案下运行。
 */
#include "workbench.hpp"
#include "brand.hpp"
#include "first_open_probe.hpp"
#include "motion_probe.hpp"
#include <QTemporaryDir>
#include <plugin_runtime/module/manager.hpp>
#include <plugin_runtime/ui/extensions.hpp>
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QElapsedTimer>
#include <QStandardPaths>
#include <QTimer>
#include <QWidget>
#include <iostream>
#include <stdexcept>

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::workbench;
using Action = ui::ExtensionAction;
#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

/** @brief 处理原生桌面事件及事务回调。 */
void spin()
{
    QEventLoop loop;
    QTimer::singleShot(25, &loop, &QEventLoop::quit);
    loop.exec();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

/** @brief 仅在操作有终局回执时继续，失败输出原始加载阶段。 */
template<class T> typename Task<T>::Snapshot waitFor(const Task<T>& task)
{
    QElapsedTimer timer;
    timer.start();
    while (!task.isReady()) {
        CHECK(timer.elapsed() < 20000);
        spin();
    }
    const auto result = task.tryResult();
    if (!result->hasValue()) throw std::runtime_error(result->error().phase + " " + result->error().message);
    spin();
    return result;
}

/** @brief 配套包只取本地输入，禁止对话和模型请求。 */
void run(Workbench& host, const QDir& location, const QString& mode)
{
    // 新旧发行包在两个同级目录中，同一组安装、升级和重启必须使用相同工作区。
    QDir parent = location;
    CHECK(parent.cdUp());
    const auto work = parent.absoluteFilePath(QCoreApplication::applicationName());
    CHECK(QDir().mkpath(work));
    waitFor(host.open(std::nullopt, work));
    CHECK(host.desktop() && !host.workspaceOpeningError());
    host.showDesktop([] {}).value();
    host.confirmDesktopStartup().value();
    const auto initial = waitFor(host.applyInitial().settled);
    std::cout << "initial errors=" << initial->value().errors.size() << std::endl;
    host.confirmBundledStartup().value();
    auto controls = host.extensionControls();
    CHECK(controls);
    const auto get = [&](const QString& id) {
        const auto all = controls->list().value();
        for (const auto& row : all)
            if (row.id == "org.loom.ai." + id) return row;
        return ui::ExtensionItem{};
    };
    const auto inventory = [&] {
        const auto all = controls->list().value();
        for (const auto& row : all) {
            if (row.builtin) continue;
            std::cout << "item " << row.id.toStdString() << ' ' << row.version.toStdString()
                      << " instances=" << row.instances << " missing=" << row.missing << " pending=" << row.pending
                      << " state=" << row.state.toStdString() << " actions=";
            for (const auto action : row.actions) std::cout << ' ' << static_cast<int>(action);
            std::cout << std::endl;
        }
    };
    const auto install = [&](const QString& id) {
        std::cout << "preview " << id.toStdString() << std::endl;
        const auto review = waitFor(controls->preview(location.filePath("loom_ai_" + id + ".pluginpkg")))->value();
        CHECK(review.item.id == "org.loom.ai." + id && !review.sha256.isEmpty());
        for (const auto& child : review.companions)
            std::cout << "peer " << child.item.id.toStdString() << ' ' << child.item.version.toStdString()
                      << " reuse=" << child.reuse << " selected=" << child.selected << std::endl;
        waitFor(controls->installReviewed(review));
        if (mode == "upgrade") {
            CHECK(review.item.version == "0.14.3");
            CHECK(get(id).pending || get(id).packageHash == review.sha256);
        } else CHECK(get(id).packageHash == review.sha256);
        inventory();
    };
    const auto remove = [&](const QString& id, Action action) {
        const auto item = get(id);
        CHECK(!item.id.isEmpty());
        std::cout << "remove " << id.toStdString() << " action=" << static_cast<int>(action) << std::endl;
        waitFor(controls->apply(action, item.id, {}, item.packageHash));
        inventory();
    };
    inventory();
    const auto desktopRows = controls->list().value();
    bool desktopFound = false;
    for (const auto& row : desktopRows) {
        if (!row.builtin || row.id != "org.pluginruntime.desktop") continue;
        CHECK(!desktopFound && row.current && row.version == "2.2.4" && !row.packageHash.isEmpty());
        desktopFound = true;
        std::cout << "DESKTOP actual=" << row.version.toStdString() << " hash=" << row.packageHash.toStdString() << std::endl;
    }
    CHECK(desktopFound);
    if (mode.startsWith("pair")) {
        for (const auto& key : {"compaction", "ui", "session", "llm"}) {
            const auto item = get(key);
            CHECK(!item.packageHash.isEmpty() && !item.missing && !item.pending && item.instances == 1);
            QFile file(location.filePath(QString("loom_ai_") + key + ".pluginpkg"));
            CHECK(file.open(QIODevice::ReadOnly));
            CHECK(item.packageHash == QString::fromLatin1(QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex()));
        }
        for (int i = 0; i < 30; ++i) spin();
        CHECK(get("ui").version == (mode.startsWith("pairOld") ? "0.14.2" : "0.14.3"));
        // 保留原先的采集和写盘负载。每次用独立目录，结束时只导出匿名时间戳。
        QTemporaryDir temp(location.filePath("frames-XXXXXX"));
        CHECK(temp.isValid());
        const QDir folder(temp.path());
        recordWindow(folder);
        for (const auto& file : {QStringLiteral("timing.csv"), QStringLiteral("paint.csv")})
            CHECK(QFile::copy(folder.filePath(file),location.filePath(mode+"-"+file)));
    } else if (mode == "upgrade") {
        CHECK(get("ui").version == "0.14.2" && get("ui").instances == 1);
        install("ui");
    } else if (mode == "prepare" || mode == "immediate") {
        install("compaction");
        install("session");
        install("ui");
        remove("ui", Action::Uninstall);
        remove("session", Action::Uninstall);
        if (mode == "immediate") install("llm");
    } else if (mode == "clear") {
        for (const auto& key : {"ui", "session"}) {
            CHECK(get(key).missing && get(key).packageHash.isEmpty());
            remove(key, Action::Uninstall);
            CHECK(get(key).id.isEmpty());
        }
        CHECK(!get("compaction").packageHash.isEmpty());
    } else if (mode == "prune") {
        remove("ui", Action::UninstallAndRemoveWorkspaceConfig);
        remove("session", Action::UninstallAndRemoveWorkspaceConfig);
    } else if (mode == "clean") {
        install("compaction");
        install("llm");
    } else if (mode == "restore") {
        CHECK(get("ui").missing && get("session").missing);
        install("llm");
    } else if (mode == "reopen") {
        for (const auto& key : {"compaction", "ui", "session", "llm"}) {
            const auto item = get(key);
            CHECK(!item.packageHash.isEmpty() && !item.missing && !item.pending && item.instances == 1);
            QFile file(location.filePath(QString("loom_ai_") + key + ".pluginpkg"));
            CHECK(file.open(QIODevice::ReadOnly));
            CHECK(item.packageHash == QString::fromLatin1(QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex()));
        }
    } else if (mode == "empty") {
        CHECK(get("ui").id.isEmpty() && get("session").id.isEmpty());
    } else throw std::runtime_error("unexpected mode");
}
} // namespace

/** @brief 独立进程复用同一个随机测试档案，核验重启后的真实目录状态。 */
int main(int argc, char** argv)
{
    try {
        if (argc==4 && QByteArray(argv[3])=="traceScale150") qputenv("QT_SCALE_FACTOR","1.5");
        if (argc==4 && QByteArray(argv[3])=="traceScale200") qputenv("QT_SCALE_FACTOR","2");
        TraceApplication app(argc, argv);
        app.setQuitOnLastWindowClosed(false);
        app.setOrganizationName("LoomTest");
        QStandardPaths::setTestModeEnabled(true);
        const auto args = app.arguments();
        CHECK(args.size() == 4 && args[2].startsWith("Linked-"));
        app.setApplicationName(args[2]);
        const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
        app.setApplicationVersion("2.2.5");
        applyBrand(app,QDir(app.applicationDirPath() + "/system/branding"),QDir(data.filePath("branding")));
        if (args[3] == "clean") {
            CHECK(data.mkpath("preferences"));
            QFile prefs(data.filePath("preferences/settings.json"));
            CHECK(prefs.open(QIODevice::WriteOnly | QIODevice::NewOnly));
            prefs.write(R"({"workbench.theme":"dark"})");
            prefs.close();
        }
        Workbench host;
        run(host, QDir(args[1]), args[3]);
        waitFor(host.close());
        host.scheduler->close().value();
        CHECK(host.closePhase() == ClosePhase::Closed);
        std::cout << "LINKED PASS " << args[3].toStdString() << std::endl;
        return EXIT_SUCCESS;
    } catch (const std::exception& ex) {
        std::cerr << "LINKED FAIL " << ex.what() << std::endl;
        return EXIT_FAILURE;
    }
}
