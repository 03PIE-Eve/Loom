/** @file single_extension.cpp
 * @brief 用独立进程在随机测试档案中核验单包安装、升级、重启和清理。只经宿主接口操作。
 */
#include "brand.hpp"
#include "workbench.hpp"
#include "startup_result.hpp"
#include "suite_service.hpp"
#include "suite_ui.hpp"
#include "workspace_extension_contract.hpp"
#include <plugin_runtime/ui/extensions.hpp>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::workbench;
using Action = ui::ExtensionAction;
const auto moduleId = QStringLiteral("org.loom.ai.ui");
const auto languageId = QStringLiteral("community.pluginruntime.language.zh-cn");
#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

/** @brief 处理宿主异步协调与窗口延迟释放，不把任务受理当作完成。 */
template<class T> typename Task<T>::Snapshot settled(const Task<T>& task)
{
    QElapsedTimer timer;
    timer.start();
    while (!task.isReady()) {
        CHECK(timer.elapsed() < 30000);
        QEventLoop loop;
        QTimer::singleShot(10, &loop, &QEventLoop::quit);
        loop.exec();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    const auto result = task.tryResult();
    CHECK(result);
    return result;
}

/** @brief 保留拒绝阶段及具体失败原因。 */
template<class T> typename Task<T>::Snapshot completed(const Task<T>& task)
{
    const auto value = settled(task);
    if (!value->hasValue()) throw std::runtime_error(value->error().phase + " " + value->error().message);
    return value;
}

/** @brief 同一对历史 DLL 分别作为来源未知的旧安装和本版新联装，逐进程区分写权限。 */
void verifySuite(Workbench& workbench, const ui::ExtensionControls& controls, const QDir& samples, const QString& step, bool desktop)
{
    const QStringList ids{QStringLiteral("org.loom.test.entry"), QStringLiteral("org.loom.test.member")};
    auto* suites = dynamic_cast<SuiteService*>(workbench.lifecycle());
    CHECK(suites);
    const auto read = [&](const QString& id) {
        const auto current = checked(controls.list());
        for (const auto& item : current)
            if (item.id == id) return item;
        return ui::ExtensionItem{};
    };
    const auto enabled = [&](bool on) {
        for (const auto& id : ids) {
            const auto item = read(id);
            CHECK(item.version == "1.0.0" && !item.missing && !item.pending && item.instances == 1);
            CHECK(item.enablement == (on ? ui::ExtensionEnablement::Enabled : ui::ExtensionEnablement::Disabled));
            const auto state = checked(workbench.lifecycle()->inspect(id));
            CHECK(on ? state.running == host::Running::Active : state.instances.empty());
        }
    };
    const auto apply = [&](host::Action action) {
        const SuiteRequest request{action, ids, ids};
        const auto review = checked(suites->reviewSuite(request));
        CHECK(review.order.size() == 2 && !review.fingerprint.isEmpty());
        const auto progress = std::make_shared<SuiteProgress>();
        CHECK(!settled(suites->applySuite(request, review.fingerprint + "0", progress))->hasValue());
        CHECK(progress->completed.isEmpty() && progress->current.isEmpty());
        if (desktop) {
            try {
                test::confirm(QDir(samples.filePath("evidence")), ids, action, [&] {
                    // 仅当前组合可继续复核。即使不涉及日志，也不能插入另一次角色切换。
                    const auto active = workbench.activeOperation();
                    CHECK(active && workbench.logsOnline());
                    const auto denied = workbench.stopLogs().tryResult();
                    CHECK(denied && !denied->hasValue() && denied->error().code == ErrorCode::ConfigConflict);
                    const auto current = workbench.activeOperation();
                    CHECK(current && current->id == active->id && workbench.logsOnline());
                });
            } catch (...) {
                // 无论回执是否到达都保留现场。不能重试写入来掩盖第一次失败。
                for (const auto& id : ids) {
                    const auto state = workbench.lifecycle()->inspect(id);
                    if (state.hasValue())
                        std::cerr << "SUITE " << id.toStdString() << " configured=" << state.value().configured
                                  << " active=" << state.value().instances.size() << " revision=" << state.value().revision << '\n';
                }
                throw;
            }
        } else {
            completed(suites->applySuite(request, review.fingerprint, progress));
            CHECK(progress->current.isEmpty() && std::equal(review.order.cbegin(), review.order.cend(),
                  progress->completed.cbegin(), progress->completed.cend()));
        }
        CHECK(!settled(suites->applySuite(request, review.fingerprint, std::make_shared<SuiteProgress>()))->hasValue());
        std::cout << "SUITE path=" << (desktop ? "desktop" : "host") << " order=" << review.order.join(",").toStdString() << '\n';
    };
    if (step == "migration" || step == "migration-config") {
        const SuiteRequest request{host::Action::Uninstall, ids, ids};
        const auto review = checked(suites->reviewSuite(request));
        CHECK(review.members.size() == 2 && review.order.isEmpty() && review.fingerprint.isEmpty());
        for (const auto& item : review.members) CHECK(item.reason == SuiteReason::Unknown && !item.selectable());
        CHECK(!settled(suites->applySuite(request, "forged", std::make_shared<SuiteProgress>()))->hasValue());
        for (const auto& id : ids) {
            const auto item = read(id);
            CHECK(item.version == "1.0.0" && !item.pending && !item.missing);
            if (step == "migration-config") {
                const bool on = id == ids.first();
                CHECK(item.instances == 1 && item.enablement ==
                    (on ? ui::ExtensionEnablement::Enabled : ui::ExtensionEnablement::Disabled));
                const auto state = checked(workbench.lifecycle()->inspect(id));
                CHECK(on ? state.running == host::Running::Active : state.instances.empty());
            } else CHECK(item.instances == 0);
        }
        CHECK(read(languageId).current && read(languageId).version == "1.0.0");
        const auto next = completed(controls.preview(samples.filePath("language-next.pluginpkg")))->value();
        completed(controls.installReviewed(next));
        CHECK(read(languageId).version == "1.0.3" && read(languageId).pending);
    } else if (step == "suite-install") {
        for (const auto& id : ids) CHECK(read(id).id.isEmpty());
        const auto entry = completed(controls.preview(samples.filePath("suite/entry.pluginpkg")))->value();
        CHECK(entry.item.id == ids.first() && entry.companions.size() == 1);
        const auto& member = entry.companions.front();
        CHECK(member.item.id == ids.last() && !member.reuse && member.selected && !member.optional);
        completed(controls.installReviewed(entry));
        enabled(true);
    } else if (step == "suite-disable") {
        enabled(true);
        apply(host::Action::Disable);
        enabled(false);
    } else if (step == "suite-remove") {
        enabled(false);
        apply(host::Action::Enable);
        enabled(true);
        apply(host::Action::Uninstall);
        for (const auto& id : ids) CHECK(read(id).id.isEmpty());
    } else {
        CHECK(step == "suite-empty");
        for (const auto& id : ids) {
            CHECK(read(id).id.isEmpty());
            const auto state = checked(workbench.lifecycle()->inspect(id));
            CHECK(state.configured == 0 && state.instances.empty() && state.installation == host::Installation::Absent);
        }
    }
}

/** @brief 比较目录、工作区引用和实际驻留来源。驻留记录不等于业务依赖已就绪。 */
void run(Workbench& host, const QDir& samples, const QString& step, const QString& mode, const QString& desktopVersion)
{
    const bool requireForecast = mode != "published";
    const auto work = samples.filePath(QCoreApplication::applicationName());
    CHECK(QDir().mkpath(work));
    completed(host.open(std::nullopt, work));
    CHECK(host.desktop() && !host.workspaceOpeningError());
    checked(host.showDesktop([] {}));
    checked(host.confirmDesktopStartup());
    completed(host.applyInitial().settled);
    checked(host.confirmBundledStartup());
    const auto controls = host.extensionControls();
    CHECK(controls && controls->outputSources && controls->installReviewed);
    const auto find = [&](const QString& id) {
        ui::ExtensionItem item;
        const auto all = checked(controls->list());
        for (const auto& row : all) {
            if (id != row.id) continue;
            CHECK(item.id.isEmpty());
            item = row;
        }
        return item;
    };
    const auto resident = [&] {
        const auto sources = checked(controls->outputSources());
        for (const auto& source : sources)
            if (source.moduleId == moduleId.toStdString()) return QString::fromStdString(source.moduleVersion);
        return QString{};
    };
    const auto check = [&](const QString& version, const QString& loaded, bool pending) {
        const auto item = find(moduleId);
        const auto actual = resident();
        std::cout << "SINGLE inventory=" << item.version.toStdString() << " resident=" << actual.toStdString()
                  << " instances=" << item.instances << " pending=" << item.pending << " missing=" << item.missing << '\n';
        CHECK(item.version == version && item.instances == 1 && !item.missing && item.pending == pending);
        CHECK(!item.packageHash.isEmpty() && actual == loaded);
    };
    const auto review = [&](const QString& name) {
        const auto preview = completed(controls->preview(samples.filePath(name + ".pluginpkg")))->value();
        CHECK(!preview.sha256.isEmpty() && preview.companions.empty());
        std::cout << "SINGLE preview=" << name.toStdString() << " pending=" << preview.item.pending
                  << " whenIdle=" << !preview.impactFingerprint.isEmpty() << '\n';
        return preview;
    };
    const auto install = [&](const ui::ExtensionPreview& preview) {
        completed(controls->installReviewed(preview));
        CHECK(find(preview.item.id).packageHash == preview.sha256);
    };
    const auto act = [&](const QString& id, Action action) {
        const auto item = find(id);
        CHECK(std::find(item.actions.begin(), item.actions.end(), action) != item.actions.end());
        completed(controls->apply(action, id, {}, item.packageHash));
    };
    const auto desktop = find("org.pluginruntime.desktop");
    CHECK(desktop.builtin && desktop.current && desktop.version == desktopVersion);
    if (step.startsWith("migration") || step.startsWith("suite-"))
        return verifySuite(host, *controls, samples, step, mode == "integrated");
    const auto previous = QStringLiteral("0.14.2");
    const auto next = QStringLiteral("0.14.3");
    if (step == "install") {
        CHECK(find(moduleId).id.isEmpty() && resident().isEmpty());
        const auto old = review("ui-old");
        CHECK(old.item.id == moduleId && old.installedHash.isEmpty() && !old.item.pending);
        install(old);
        check(previous, previous, false);
        CHECK(!settled(controls->installReviewed(old))->hasValue());
        act(moduleId, Action::Disable);
        install(review("ui-old"));
        CHECK(find(moduleId).enablement == ui::ExtensionEnablement::Disabled);
        check(previous, previous, false);
        std::cout << "SINGLE scenario=update-disabled-resident\n";
        const auto disabledNext = review("ui-next");
        CHECK(disabledNext.impactFingerprint.isEmpty() && (!requireForecast || disabledNext.item.pending));
        install(disabledNext);
        check(next, previous, true);
        CHECK(find(moduleId).enablement == ui::ExtensionEnablement::Disabled);
        const auto rollback = review("ui-old");
        CHECK(!rollback.item.pending);
        install(rollback);
        check(previous, previous, false);
        CHECK(find(moduleId).enablement == ui::ExtensionEnablement::Disabled);
        act(moduleId, Action::Enable);
        check(previous, previous, false);
    } else if (step == "update") {
        check(previous, previous, false);
        const auto incoming = review("ui-next");
        CHECK(incoming.installedVersion == previous && incoming.impactFingerprint.isEmpty());
        if (requireForecast) {
            CHECK(incoming.item.pending && !incoming.item.state.isEmpty());
            auto stale = incoming;
            stale.item.pending = false;
            CHECK(!settled(controls->installReviewed(stale))->hasValue());
            check(previous, previous, false);
        }
        auto altered = incoming;
        altered.path = samples.filePath("bad.pluginpkg");
        CHECK(!settled(controls->installReviewed(altered))->hasValue());
        check(previous, previous, false);
        install(incoming);
        check(next, previous, true);
        CHECK(!settled(controls->installReviewed(incoming))->hasValue());
        install(review("ui-old"));
        check(previous, previous, false);
        std::cout << "SINGLE scenario=restore-newer-over-resident\n";
        act(moduleId, Action::Uninstall);
        const auto kept = find(moduleId);
        CHECK(kept.missing && kept.packageHash.isEmpty() && kept.instances == 1 && !kept.pending);
        CHECK(resident() == previous);
        const auto restored = review("ui-next");
        CHECK(restored.installedHash.isEmpty() && restored.impactFingerprint.isEmpty());
        if (requireForecast) CHECK(restored.item.pending);
        install(restored);
        check(next, previous, true);
    } else if (step == "keep") {
        check(next, next, false);
        act(moduleId, Action::Uninstall);
        const auto missing = find(moduleId);
        CHECK(missing.missing && missing.packageHash.isEmpty() && missing.instances == 1 && !missing.pending);
        install(review("ui-next"));
        check(next, next, false);
        act(moduleId, Action::Uninstall);
    } else if (step == "forget") {
        CHECK(find(moduleId).missing && find(moduleId).packageHash.isEmpty());
        act(moduleId, Action::Uninstall);
        CHECK(find(moduleId).id.isEmpty());
    } else if (step == "clear") {
        CHECK(find(moduleId).id.isEmpty() && resident().isEmpty());
        install(review("ui-next"));
        check(next, next, false);
        act(moduleId, Action::UninstallAndRemoveWorkspaceConfig);
        CHECK(find(moduleId).id.isEmpty());
    } else if (step == "language") {
        CHECK(find(moduleId).id.isEmpty() && resident().isEmpty());
        install(review("language-old"));
        CHECK(!find(languageId).pending && !find(languageId).current);
        act(languageId, Action::Enable);
        CHECK(find(languageId).pending);
        act(languageId, Action::Disable);
        CHECK(!find(languageId).pending);
        act(languageId, Action::Enable);
    } else if (step == "translate") {
        CHECK(find(languageId).current && !find(languageId).pending);
        const auto translation = review("language-next");
        if (requireForecast) CHECK(translation.item.pending && !translation.item.state.isEmpty());
        install(translation);
        CHECK(find(languageId).current && find(languageId).pending);
    } else if (step == "remove-language") {
        CHECK(find(languageId).current && !find(languageId).pending && find(languageId).version == "1.0.3");
        act(languageId, Action::Uninstall);
        CHECK(find(languageId).id.isEmpty());
    } else {
        CHECK(step == "empty");
        const auto all = checked(controls->list());
        CHECK(std::all_of(all.begin(), all.end(), [](const auto& row) { return row.builtin; }));
        CHECK(resident().isEmpty());
    }
}
} // namespace

/** @brief 仅允许由测试脚本生成的档案名，所有阶段复用该档案并正常关闭宿主。 */
int main(int argc, char** argv)
{
    try {
        QApplication app(argc, argv);
        app.setQuitOnLastWindowClosed(false);
        app.setOrganizationName("LoomTest");
        QStandardPaths::setTestModeEnabled(true);
        const auto args = app.arguments();
        CHECK(args.size() == 6 && !args[5].isEmpty() && (args[4] == "candidate" || args[4] == "published" || args[4] == "integrated"));
        CHECK(QRegularExpression("^Single-[a-f0-9]{32}$").match(args[2]).hasMatch());
        app.setApplicationName(args[2]);
        app.setApplicationVersion(PLUGIN_RUNTIME_PRODUCT_VERSION);
        const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
        CHECK(data.dirName() == args[2] && ((args[3] != "install" && args[3] != "suite-install") || !data.exists()));
        applyBrand(app, QDir(app.applicationDirPath() + "/system/branding"), QDir(data.filePath("branding")));
        Workbench host;
        run(host, QDir(args[1]), args[3], args[4], args[5]);
        completed(host.close());
        checked(host.scheduler->close());
        CHECK(host.closePhase() == ClosePhase::Closed);
        std::cout << "SINGLE PASS " << args[3].toStdString() << std::endl;
        return EXIT_SUCCESS;
    } catch (const StartupError& error) {
        std::cerr << "SINGLE FAIL " << error.detail.phase << " " << error.what() << std::endl;
        return EXIT_FAILURE;
    } catch (const std::exception& error) {
        std::cerr << "SINGLE FAIL " << error.what() << std::endl;
        return EXIT_FAILURE;
    }
}
