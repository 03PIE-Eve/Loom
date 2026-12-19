/** @file linked_probe.cpp
 * @brief 用正式配套包验证重开工作区后的联装与引用清理。仅在一次性测试档案下运行。
 */
#include "workbench.hpp"
#include "brand.hpp"
#include "product_profile.hpp"
#include "workspace_extension_contract.hpp"
#include "motion_probe.hpp"
#include <plugin_runtime/module/manager.hpp>
#include <plugin_runtime/ui/extensions.hpp>
#include <QApplication>
#include <QDir>
#include <QCryptographicHash>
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
    const auto work = location.absoluteFilePath(QCoreApplication::applicationName());
    CHECK(QDir().mkpath(work));
    const bool upgrade = mode == "upgrade" || mode == "affected";
    const bool previouslyAffected = mode == "affected" || mode == "control";
    const auto app = QCoreApplication::applicationDirPath();
    const auto data = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const auto archive = location.filePath("new-desktop.pluginpkg");
    if (upgrade) {
        const auto base = ProductProfile::read(app).value().package(ProductRole::Desktop).value();
        const auto next = extensions::Catalog::previewBundled(archive).value();
        CHECK(base.version == "2.2.2" && next.version == "2.2.3" && next.updateSource);
        BundleOverlays store(data, app, base.workbenchContract);
        store.stage({next.moduleId, archive, next.packageHash, base.packageHash,
                     *next.updateSource, next.workbenchVersion, next.workbenchContract}, base).value();
    }
    waitFor(host.open(std::nullopt, work));
    if (upgrade) CHECK(host.selectedBundles() == BundleLaunch::Trial);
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
        CHECK(get(id).packageHash == review.sha256);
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
    if (upgrade || mode == "continued" || previouslyAffected) {
        const auto rows = controls->list().value();
        bool sawDesktop = false;
        for (const auto& item : rows) {
            if (item.id != "org.pluginruntime.desktop") continue;
            CHECK(item.builtin && item.current);
            std::cout << "DESKTOP " << item.version.toStdString() << " phase=" << mode.toStdString()
                      << " hash=" << item.packageHash.toStdString() << std::endl;
            if (mode == "control") CHECK(item.version == "2.2.2");
            else {
                CHECK(host.selectedBundles() == BundleLaunch::Confirmed);
                CHECK(item.packageHash == extensions::Catalog::previewBundled(archive).value().packageHash);
            }
            sawDesktop = true;
        }
        CHECK(sawDesktop);
        for (const auto& key : {"ui", "session"}) {
            const auto item = get(key);
            CHECK(item.instances == 1 && !item.pending && !item.packageHash.isEmpty());
            CHECK(item.missing == previouslyAffected);
            const auto file = location.filePath(QString("loom_ai_") + key + ".pluginpkg");
            QFile package(file);
            CHECK(package.open(QIODevice::ReadOnly));
            CHECK(item.packageHash == QString::fromLatin1(QCryptographicHash::hash(package.readAll(), QCryptographicHash::Sha256).toHex()));
        }
        if (!previouslyAffected) CHECK(initial->value().errors.size() == 0);
    } else if (mode == "pair") {
        install("session");
        install("ui");
    } else if (mode == "film") {
        for (const auto& key : {"compaction", "ui", "session", "llm"}) {
            const auto item = get(key);
            CHECK(!item.packageHash.isEmpty() && !item.missing && !item.pending);
        }
        for (int i = 0; i < 30; ++i) spin();
        recordWindow(location);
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
            CHECK(!item.packageHash.isEmpty() && !item.missing && !item.pending);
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
        QApplication app(argc, argv);
        app.setQuitOnLastWindowClosed(false);
        app.setOrganizationName("LoomTest");
        QStandardPaths::setTestModeEnabled(true);
        const auto args = app.arguments();
        CHECK(args.size() == 4 && args[2].startsWith("Linked-"));
        app.setApplicationName(args[2]);
        const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
        app.setApplicationVersion(app.applicationFilePath().contains("previous_probe") ? "2.2.2" : "2.2.3");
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
