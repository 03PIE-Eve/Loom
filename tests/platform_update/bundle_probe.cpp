/** @file bundle_probe.cpp
 * @brief 在隔离进程中使用独立构建的预装包验证真实工作台。
 */
#include "product_profile.hpp"
#include "package_p.hpp"
#include "../workbench_test_session.hpp"
#include "../host/live/live_update.hpp"
#include "staged_notifications.hpp"
#include "staged_desktop_lifecycle.hpp"
#include "staged_output_archive.hpp"
#include "workbench.hpp"
#include "workspace_extension_contract.hpp"
#include <plugin_runtime/module/manager.hpp>
#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>
#include <QVersionNumber>
#include <algorithm>
#include <iostream>
#include <iterator>
#include <stdexcept>
#ifdef PLUGIN_RUNTIME_UI_LIBRARY
#include <qt_windows.h>
#endif

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::workbench;

enum class StagedCase {
    Workbench, Trial, VersionedLogsTrial, ConfirmedLogsRecovery, ConfigurationArchive, HistoricalOutput, PublicationArchive,
    NotificationArchive, NotificationArchiveFault, WorkspaceRecovery, Language, DesktopLifecycle, LiveUpdate
};

/** @brief 指定装配场景是否需要冷启动验证，以及每个子进程的运行时限。 */
struct StagedCaseMode {
    const char* argument;
    StagedCase test;
    bool reopen;
    int processSeconds = 45;
};
constexpr StagedCaseMode stagedCases[]{
    {"--workbench", StagedCase::Workbench, false},
    {"--desktop-lifecycle", StagedCase::DesktopLifecycle, false, PLUGIN_RUNTIME_DESKTOP_LIFECYCLE_SECONDS},
    {"--live-update", StagedCase::LiveUpdate, true},
    {"--language", StagedCase::Language, true},
    {"--trial", StagedCase::Trial, true},
    {"--versioned-logs-trial", StagedCase::VersionedLogsTrial, true},
    {"--confirmed-logs-recovery", StagedCase::ConfirmedLogsRecovery, true},
    {"--configuration-archive", StagedCase::ConfigurationArchive, false},
    {"--historical-output", StagedCase::HistoricalOutput, true},
    {"--publication-archive", StagedCase::PublicationArchive, true},
    {"--notification-archive", StagedCase::NotificationArchive, true},
    {"--notification-archive-fault", StagedCase::NotificationArchiveFault, false},
    {"--workspace-recovery", StagedCase::WorkspaceRecovery, true}
};

/** @brief 按完整参数名选择场景，未知名称由入口处理。 */
const StagedCaseMode* stagedCase(const QString& argument)
{
    const auto found = std::find_if(std::begin(stagedCases), std::end(stagedCases), [&](const auto& sample) {
        return argument == QLatin1String(sample.argument);
    });
    return found == std::end(stagedCases) ? nullptr : found;
}
constexpr auto privateDisk = "# STAGED_ARCHIVE_PRIVATE_DISK\nformatVersion: 1\nplugins: []\n";
constexpr auto privateDraft = "STAGED_ARCHIVE_PRIVATE_DRAFT";

/** @brief 发布构建也检查所有验收条件。 */
void require(bool condition, const char* description)
{
    if (!condition) throw std::runtime_error(description);
}

/** @brief 提取宿主结果值，保留失败阶段和诊断。 */
template<class T>
T checked(Result<T> result)
{
    if (!result.hasValue())
        throw std::runtime_error(result.error().phase + " " + result.error().message);
    return std::move(result).value();
}

/** @brief 断言无返回值的宿主调用成功。 */
void checked(Result<void> result)
{
    if (!result.hasValue())
        throw std::runtime_error(result.error().phase + " " + result.error().message);
}

/** @brief 推进 Qt 调度器并等待成功回执。 */
template<class T>
typename Task<T>::Snapshot await(const Task<T>& task)
{
    QElapsedTimer timer;
    timer.start();
    while (!task.isReady()) {
        require(timer.elapsed() < 10000, "The workbench operation timed out.");
        QTest::qWait(5);
    }
    const auto result = task.tryResult();
    if (!result->hasValue()) throw std::runtime_error(result->error().phase + " " + result->error().message);
    return result;
}

/** @brief 在有界时间内等待指定条件成立，包括预期的失败终态。 */
template<class Predicate>
void until(Predicate condition, const char* description)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        require(timer.elapsed() < 8000, description);
        QTest::qWait(5);
    }
}

/** @brief 检查管理器在工作台隔离域中的输入租约和会话发布情况。 */
void verifyPublishedContracts(const Workbench& host)
{
    const auto graph = checked(host.kernel->services().dependencyGraph());
    const auto binding = [&](const char* name) -> const ServiceBindingSnapshot& {
        const auto found = std::find_if(graph.bindings.cbegin(), graph.bindings.cend(), [&](const auto& entry) {
            return entry.binding.key.name == name && entry.binding.key.realm != RealmId{1} &&
                   entry.binding.state == BindingState::Published;
        });
        require(found != graph.bindings.cend(), name);
        return *found;
    };
    require(!binding(workspaceInputsKey).consumers.empty(), "The extension module did not consume the current inputs ABI.");
    require(binding(workspaceSessionKey).managedProvider, "The extension module did not publish the current session ABI.");
}

/** @brief 按三个预装角色逐项核验扩展清单和当前桌面身份。 */
void verifyInventory(const Workbench& host)
{
    using ui::ExtensionKind;
    const auto controls = host.extensionControls();
    require(controls && controls->list && controls->findGitHub && controls->previewGitHub && controls->checkUpdates,
            "The installed workspace extension controls did not publish the online capabilities.");
    const auto items = checked(controls->list());
    /** @brief 已安装角色应具有的模块、插件及类型。 */
    struct Identity { const char* module; const char* plugin; ExtensionKind kind; };
    const Identity expected[]{
        {desktopLogModuleId, desktopLogPluginId, ExtensionKind::Service},
        {workspaceExtensionsModuleId, workspaceExtensionsId, ExtensionKind::Service},
        {desktopModuleId, desktopId, ExtensionKind::Desktop},
    };
    for (const auto& role : expected) {
        const auto found = std::find_if(items.cbegin(), items.cend(), [&](const auto& item) {
            const auto& module = item.moduleId.isEmpty() ? item.id : item.moduleId;
            return module == QLatin1String(role.module) && item.pluginId == QLatin1String(role.plugin);
        });
        require(found != items.cend() && found->builtin && found->kind == role.kind &&
                !found->version.isEmpty() && found->packageHash.size() == 64, role.module);
        if (role.kind == ExtensionKind::Desktop) require(found->current, "The staged Ela desktop is not active.");
    }
}

/** @brief 首个进程启用语言包，重开时检查实际命令文本。 */
void verifyLanguage(const Workbench& host, const QString& archive, bool reader)
{
    using namespace plugin_runtime::extensions;
    const auto controls = host.extensionControls();
    QTemporaryDir inspected;
    require(inspected.isValid(), "Could not inspect the staged language archive");
    const auto package = checked(extensions::detail::unpack(archive, inspected.path()));
    require(package.kind == "language", "The staged language fixture must be a language pack.");
    if (!reader) {
        const auto review = await(controls->preview(archive));
        require(review->value().sha256 == package.packageHash, "Incorrect language review digest.");
        await(controls->installReviewed(review->value()));
        await(controls->apply(ui::ExtensionAction::Enable, package.moduleId, {}, package.packageHash));
    }
    const auto inventory = checked(controls->list());
    const auto found = std::find_if(inventory.cbegin(), inventory.cend(), [&](const auto& item) {
        return item.id == package.moduleId;
    });
    require(found != inventory.cend() && found->current == reader && found->pending != reader &&
            !found->missing && found->defaultOnNextLaunch, "Unexpected language activation or restart state.");
    if (!reader) return;
    QFile file(inspected.filePath(QLatin1String(extensions::detail::localizationSnapshotFile)));
    require(file.open(QIODevice::ReadOnly), "Could not read the verified localization snapshot.");
    const auto translations = QJsonDocument::fromJson(file.readAll()).object().value(desktopModuleId).toObject();
    const auto expected = translations.value("workbench.start").toString();
    require(!expected.isEmpty() && QCoreApplication::translate("PluginRuntimeDesktop", "workbench.start") == expected,
            "The staged language pack did not translate Start after restart.");
    for (const auto window : QApplication::topLevelWidgets()) {
        const auto action = window->findChild<QAction*>("PluginRuntimeOpenHome");
        if (action && action->text() == expected) {
            std::cout << "Translated Start command: " << expected.toUtf8().constData() << '\n';
            return;
        }
    }
    throw std::runtime_error("The desktop did not expose the localized Start command.");
}

/** @brief 暂存随附包作为试用夹具，重开时只读取用于核对的包身份。 */
extensions::Package installedBundleTrial(const QString& applicationData, ProductRole role, bool reopened)
{
    const auto installation = QCoreApplication::applicationDirPath();
    const auto profile = checked(ProductProfile::read(installation));
    const auto package = checked(profile.package(role));
    require(package.updateSource && !package.workbenchVersion.isEmpty() && !package.workbenchContract.isEmpty(),
            "The staged package must declare its source and Workbench compatibility.");
    if (reopened) return package;
    BundleOverlays state(applicationData, installation, package.workbenchContract);
    auto current = package;
    current.version = "0.0.0";
    current.packageHash = QString(64, 'a');
    const auto archive = profile.plugin(role).archive;
    const auto candidate = QDir(installation).filePath("system/packages/" + archive);
    checked(state.stage({package.moduleId, candidate, package.packageHash, current.packageHash,
        *package.updateSource, package.workbenchVersion, package.workbenchContract}, current));
    return package;
}

/** @brief 校验独立构建的新版日志包，在第一个子进程中暂存供本次启动试用。 */
extensions::Package versionedLogsTrial(const QString& candidatePath, const QString& applicationData, bool reopened)
{
    const auto installation = QCoreApplication::applicationDirPath();
    const auto current = checked(checked(ProductProfile::read(installation)).logs());
    const auto candidate = checked(extensions::Catalog::previewBundled(candidatePath));
    require(current.updateSource && candidate.updateSource == current.updateSource &&
            candidate.moduleId == current.moduleId && candidate.pluginId == current.pluginId,
            "The versioned logs package does not match the installed source and module identity.");
    require(candidate.packageHash != current.packageHash &&
            QVersionNumber::fromString(candidate.version) > QVersionNumber::fromString(current.version) &&
            candidate.workbenchContract == current.workbenchContract,
            "Use a strictly newer logs archive built for the installed Workbench contract.");
    if (!reopened) {
        BundleOverlays state(applicationData, installation, current.workbenchContract);
        checked(state.stage({candidate.moduleId, candidatePath, candidate.packageHash, current.packageHash,
            *candidate.updateSource, candidate.workbenchVersion, candidate.workbenchContract}, current));
    }
    return candidate;
}

/** @brief 核对工作台报告、实际加载的 DLL 与试用或确认状态。 */
void verifyTrialBundle(const Workbench& host, const extensions::Package& candidate, const QString& applicationData, bool reopened)
{
    require(host.selectedBundles() == (reopened ? BundleLaunch::Confirmed : BundleLaunch::Trial),
            "The package did not enter the expected trial or confirmed state.");
    const auto items = checked(host.extensionControls()->list());
    const auto shown = std::find_if(items.cbegin(), items.cend(), [&](const auto& item) {
        return item.id == candidate.moduleId;
    });
    require(shown != items.cend() && shown->builtin && shown->version == candidate.version &&
            shown->packageHash == candidate.packageHash, "Extension inventory did not report the loaded bundle.");

    const auto modules = checked(module::ModuleManager{}.snapshot());
    const auto sameModule = [&](const auto& generation) { return generation.manifest.moduleId == candidate.moduleId.toStdString(); };
    const auto loaded = std::find_if(modules.cbegin(), modules.cend(), sameModule);
    require(loaded != modules.cend() && std::count_if(modules.cbegin(), modules.cend(), sameModule) == 1 &&
            loaded->manifest.moduleVersion == candidate.version.toStdString() &&
            loaded->manifest.sha256 == candidate.sha256.toStdString(),
            "The actual Qt module generation did not match the candidate DLL.");
    const auto overlayRoot = QFileInfo(QDir(applicationData).filePath("bundle-updates")).canonicalFilePath();
    const auto image = QFileInfo(QString::fromStdString(loaded->libraryPath)).canonicalFilePath();
    require(!overlayRoot.isEmpty() && image.startsWith(overlayRoot + '/', Qt::CaseInsensitive),
            "The candidate DLL did not load from the verified overlay directory.");
}

/** @brief 模拟已确认日志包损坏，恢复时保留无关的桌面确认记录。 */
void rejectBrokenConfirmedLogs(const QString& workspace, const QString& applicationData)
{
    const auto installation = QCoreApplication::applicationDirPath();
    const auto logs = installedBundleTrial(applicationData, ProductRole::Logs, false);
    BundleOverlays logsTrial(applicationData, installation, logs.workbenchContract);
    const auto first = checked(logsTrial.select(BundleLaunch::Trial));
    require(first.size() == 1 && first.front().moduleId == logs.moduleId, "The Logs overlay was not staged.");
    checked(logsTrial.confirm());

    const auto desktop = installedBundleTrial(applicationData, ProductRole::Desktop, false);
    BundleOverlays desktopTrial(applicationData, installation, desktop.workbenchContract);
    require(checked(desktopTrial.select(BundleLaunch::Trial)).size() == 2, "The Desktop overlay was not staged.");
    checked(desktopTrial.confirm());

    require(QFile::remove(first.front().manifestPath), "Could not simulate a missing unpacked Logs manifest.");
    BundleOverlays confirmed(applicationData, installation, logs.workbenchContract);
    require(checked(confirmed.select(BundleLaunch::Confirmed)).size() == 2,
            "The archives must pass inspection before the Logs runtime is loaded.");

    Workbench host(true, BundleLaunch::Confirmed);
    const auto opening = host.open(std::nullopt, workspace);
    until([&] { return opening.isReady(); }, "Opening the workbench with damaged confirmed Logs did not settle.");
    const auto result = opening.tryResult();
    const auto failedAsExpected = !result->hasValue() && host.failedBundle() && host.failedBundleIdentified() &&
        host.selectedBundles() == BundleLaunch::Confirmed;
    if (failedAsExpected) checked(host.rejectBundledStartup());
    await(host.close());
    checked(host.scheduler->close());
    require(failedAsExpected, "A confirmed Logs runtime load failure did not request overlay recovery.");

    BundleOverlays recovered(applicationData, installation, logs.workbenchContract);
    const auto active = checked(recovered.select(BundleLaunch::Confirmed));
    require(active.size() == 1 && active.front().moduleId == desktop.moduleId,
            "Recovery must remove the failed Logs pin and preserve the confirmed Desktop pin.");

    installedBundleTrial(applicationData, ProductRole::Logs, false);
    BundleOverlays retried(applicationData, installation, logs.workbenchContract);
    const auto repaired = checked(retried.select(BundleLaunch::Trial));
    require(repaired.size() == 2 && QFile::exists(first.front().manifestPath),
            "Retrying the same official package did not restore its missing runtime manifest.");
    // 读阶段核验原回退组合，先撤销这里单独验证的重试。
    checked(retried.reject(logs.moduleId));
}

/** @brief 在各顶层窗口中查找可见的目标控件。 */
template<class T>
T* visibleWidget(const char* name)
{
    for (auto* window : QApplication::topLevelWidgets())
        for (auto* child : window->findChildren<T*>(QLatin1String(name)))
            if (child->isVisible()) return child;
    return nullptr;
}

/** @brief 保留原始字节以检查工作区文件是否被意外改写。 */
QByteArray readFile(const QString& path)
{
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "Could not open the fixture file.");
    const auto bytes = file.readAll();
    require(file.error() == QFileDevice::NoError, "Could not read the fixture file.");
    return bytes;
}

/** @brief 保留关闭后检查归档所需的运行身份和冲突记录。 */
struct ConfigurationArchiveRun {
    ui::detail::DesktopArchiveHandle archive;
    QString run;
    ui::detail::LogRecord conflict;
};

/** @brief 在真实桌面上制造配置冲突，并验证恢复后的保存流程。 */
ConfigurationArchiveRun exerciseConfigurationArchive(Workbench& host, const QString& workspace)
{
    const auto bindings = checked(host.kernel->services().snapshot());
    const auto active = std::find_if(bindings.cbegin(), bindings.cend(), [](const auto& binding) {
        return binding.key.name == desktopLogServiceKey && binding.state == BindingState::Published;
    });
    require(active != bindings.cend(), "The logs plugin did not publish its archive.");
    const auto resource = checked(host.kernel->services().find<ui::detail::DesktopArchiveHandle>(active->key));
    ui::detail::DesktopArchiveHandle archive;
    checked(resource.withService([&](const auto& value) { archive = value; }));
    require(bool(archive), "The logs plugin published an empty archive.");
    const auto run = archive->currentRun();

    checked(host.desktop()->refresh());
    QWidget* welcome = nullptr;
    until([&] { return (welcome = visibleWidget<QWidget>("PluginRuntimeWelcomePage")); }, "The real workbench did not show its home page.");
    QAction* configuration = nullptr;
    until([&] {
        configuration = welcome->window()->findChild<QAction*>("PluginRuntimeConfigurationFile");
        if (!configuration)
            for (auto* top : QApplication::topLevelWidgets())
                if ((configuration = top->findChild<QAction*>("PluginRuntimeConfigurationFile"))) break;
        return configuration && configuration->isEnabled();
    }, "The workbench configuration action is unavailable.");
    configuration->trigger();
    QPlainTextEdit* editor = nullptr;
    until([&] { return (editor = visibleWidget<QPlainTextEdit>("PluginRuntimeConfigEditor")); }, "The real configuration editor did not open.");
    auto* dialog = editor->window();
    auto* save = dialog->findChild<QPushButton*>("PluginRuntimeConfigSave");
    auto* rebase = dialog->findChild<QPushButton*>("PluginRuntimeConfigRebase");
    auto* relatedLog = dialog->findChild<QPushButton*>("PluginRuntimeConfigOpenLog");
    require(save && rebase && relatedLog, "The configuration dialog did not publish its save actions.");
    until([&] { return save->isEnabled(); }, "The accepted workspace could not be saved.");
    editor->setPlainText(QLatin1String(privateDraft));

    const auto file = QDir(workspace).filePath("session.yaml");
    QProcess editorProcess;
    editorProcess.start(QCoreApplication::applicationFilePath(), {"--configuration-external-write", file});
    require(editorProcess.waitForStarted(5000) && editorProcess.waitForFinished(10000) &&
            editorProcess.exitStatus() == QProcess::NormalExit && editorProcess.exitCode() == 0,
            "A separate process could not create the configuration conflict.");
    const auto writer = editorProcess.readAllStandardOutput().trimmed().toLongLong();
    require(writer > 0 && writer != QCoreApplication::applicationPid(), "The conflict did not come from an independent writer.");

    const auto waitForEvent = [&](const char* code) {
        std::optional<ui::detail::LogRecord> result;
        until([&] {
            const auto warning = archive->scanDescending(run, 0, [&](const auto& entry) {
                if (entry.diagnosticCode != QLatin1String(code)) return true;
                result = entry;
                return false;
            });
            require(warning.isEmpty(), "The live archive could not be queried.");
            return result.has_value();
        }, code);
        return *result;
    };
    save->click();
    const auto conflict = waitForEvent("CONFIG_SAVE_CONFLICT");
    require(rebase->isEnabled() && relatedLog->isVisible() && conflict.operation && !conflict.entry.owner &&
            conflict.entry.level == ui::OutputLevel::Error && readFile(file) == privateDisk,
            "The configuration conflict was not preserved and reported.");
    relatedLog->click();
    until([&] {
        const auto output = visibleWidget<QPlainTextEdit>("WorkbenchHostOutput");
        return output && output->textCursor().selectedText().contains(QString::fromStdString(conflict.entry.text));
    }, "View related logs did not select the conflict event.");
    require(editor->toPlainText() == QLatin1String(privateDraft), "Opening the exact conflict log changed the draft.");
    rebase->click();
    require(waitForEvent("CONFIG_REBASE_ACCEPTED").operation == conflict.operation && readFile(file) == privateDisk,
            "The disk rebase was not correlated with the conflict.");
    save->click();
    require(waitForEvent("CONFIG_SAVE_WRITTEN").operation == conflict.operation, "The save was not correlated with the conflict.");
    const auto saved = readFile(file);
    require(editor->toPlainText() == QLatin1String(privateDraft) && saved != privateDisk && !saved.contains(privateDraft) &&
            !checked(host.session->snapshot()).store.dirty, "The reviewed workspace and editor draft were not kept separate.");
    save->click();
    const auto later = waitForEvent("CONFIG_SAVE_UNCHANGED");
    require(later.operation && *conflict.operation < *later.operation, "A later save reused the finished conflict operation.");
    return {std::move(archive), run, conflict};
}

/** @brief 检查工作台关闭后冲突、恢复与落盘记录仍然关联到同一操作。 */
void verifyClosedConfigurationArchive(const ConfigurationArchiveRun& receipt, const QString& workspace)
{
    const auto runs = receipt.archive->runs();
    require(std::any_of(runs.cbegin(), runs.cend(), [&](const auto& run) {
        return run.id == receipt.run && run.state == ui::detail::LogRunState::Ended;
    }), "The actual run was not cleanly finalized.");
    const auto archiveRoot = receipt.archive->directoryFor(receipt.run);
    require(!archiveRoot.isEmpty(), "The logs plugin lost the finalized archive root.");
    const QDir run(QDir(archiveRoot).filePath(receipt.run));
    require(!run.exists("active.lock"), "The log plugin retained the archive lock after shutdown.");
    const auto segments = run.entryList({"events-*.jsonl"}, QDir::Files);
    require(!segments.isEmpty(), "The log plugin did not persist its event segments.");
    for (const auto& segment : segments) {
        const auto bytes = readFile(run.filePath(segment));
        require(!bytes.contains(privateDraft) && !bytes.contains("STAGED_ARCHIVE_PRIVATE_DISK") &&
                !bytes.contains(workspace.toUtf8()) && !bytes.contains("session.yaml"),
                "The saved diagnostics include private configuration or path text.");
    }
    const auto located = receipt.archive->locate(receipt.run, receipt.conflict.entry.sequence);
    require(located && located->eventId == receipt.conflict.eventId &&
            located->diagnosticCode == "CONFIG_SAVE_CONFLICT" && located->operation == receipt.conflict.operation,
            "The archived conflict no longer resolves by its original output sequence.");
    std::vector<QString> codes;
    const auto warning = receipt.archive->scanDescending(receipt.run, 0, [&](const auto& entry) {
        if (entry.operation == receipt.conflict.operation) codes.push_back(entry.diagnosticCode);
        return true;
    });
    std::reverse(codes.begin(), codes.end());
    require(warning.isEmpty() && codes == std::vector<QString>{"CONFIG_SAVE_CONFLICT", "CONFIG_REBASE_ACCEPTED", "CONFIG_SAVE_WRITTEN"},
            "The closed archive lost one of the correlated configuration events.");
}

/** @brief 仅在临时工作区装配三件预装插件，按场景选择是否复用父进程准备的用户目录。 */
void runStagedWorkbench(StagedCase test, const QString& workspace, bool reader, const QString& updatePackage,
                        const QString& trialProfile)
{
    QStandardPaths::setTestModeEnabled(true);
    require(QFileInfo(workspace).isDir(), "The isolated workspace is unavailable.");
#ifdef PLUGIN_RUNTIME_UI_LIBRARY
    // 在任何桌面或扩展装载之前检查实际映像。测试本身不得调用共享 UI 导出函数。
    const auto library = QDir(QCoreApplication::applicationDirPath()).filePath(PLUGIN_RUNTIME_UI_LIBRARY);
    require(GetModuleHandleW(QDir::toNativeSeparators(library).toStdWString().c_str()) != nullptr,
            "The workbench must load its UI runtime before workspace extensions.");
#endif
    const bool versionedTrial = test == StagedCase::VersionedLogsTrial;
    const bool workspaceRecovery = test == StagedCase::WorkspaceRecovery;
    const bool language = test == StagedCase::Language;
    const bool bundleTrial = versionedTrial || workspaceRecovery || test == StagedCase::Trial;
    const bool recoverLogs = test == StagedCase::ConfirmedLogsRecovery;
    const bool sharedProfile = bundleTrial || recoverLogs || language || test == StagedCase::LiveUpdate;
    QCoreApplication::setApplicationName(sharedProfile ? QFileInfo(trialProfile).fileName()
        : "PluginRuntime-Bundles-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
    const auto data = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QVector<extensions::Package> candidates;
    if (sharedProfile) {
        const auto expected = QFileInfo(trialProfile).canonicalFilePath();
        require(!expected.isEmpty() && QFileInfo(data).canonicalFilePath().compare(expected, Qt::CaseInsensitive) == 0,
                "The child did not resolve the parent-owned test profile.");
        if (recoverLogs && !reader) {
            rejectBrokenConfirmedLogs(workspace, data);
            return;
        }
        if (versionedTrial) {
            candidates.push_back(versionedLogsTrial(updatePackage, data, reader));
        } else if (recoverLogs || workspaceRecovery) {
            candidates.push_back(installedBundleTrial(data, ProductRole::Desktop, reader));
        } else if (test == StagedCase::Trial) {
            for (const auto role : {ProductRole::Logs, ProductRole::Extensions, ProductRole::Desktop})
                candidates.push_back(installedBundleTrial(data, role, reader));
        }
    }
    const auto sessionFile = QDir(workspace).filePath("session.yaml");
    const QByteArray broken = "formatVersion: 1\nplugins: [unterminated\n";
    const QString requestedDesktop = QStringLiteral("org.example.requested-desktop");
    if (workspaceRecovery) {
        QSaveFile file(sessionFile);
        const QByteArray bytes = reader ? QByteArray("formatVersion: 1\nplugins: []\n") : broken;
        require(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit(),
                "Could not create the recovery workspace fixture.");
        if (!reader) checked(DesktopSelection(extensions::Catalog::defaultRoot()).request(requestedDesktop));
    }
    std::optional<StagedNotification> notification;
    if (test == StagedCase::NotificationArchive) notification = reader ? StagedNotification::Read : StagedNotification::Seed;
    if (test == StagedCase::NotificationArchiveFault) notification = StagedNotification::Fault;
    if (notification) prepareStagedNotification(workspace, *notification);
    Workbench host(!language, recoverLogs ? BundleLaunch::Confirmed : BundleLaunch::Trial);
    std::optional<ConfigurationArchiveRun> archive;
    const auto close = [&] {
        await(host.close());
        checked(host.scheduler->close());
        require(!host.session && !host.kernel && !host.desktop(), "The workbench retained resources after close.");
    };
    try {
        std::cerr << "Opening staged workbench\n";
        await(host.open(std::nullopt, workspace));
        require(bool(host.desktop()), "The staged desktop did not start.");
        if (workspaceRecovery && !reader) {
            require(host.workspaceOpeningError().has_value() && !host.session && !host.failedBundle(),
                    "The invalid workspace was attributed to the desktop or opened a writable session.");
            require(!host.showDesktop([] {}).hasValue() && !host.confirmDesktopStartup().hasValue() &&
                    !host.confirmBundledStartup().hasValue() &&
                    !host.desktop()->isVisible(), "Recovery confirmed or showed the selected desktop.");
            {
                QDirIterator state(data, {"state.json"}, QDir::Files, QDirIterator::Subdirectories);
                require(state.hasNext(), "The trial did not persist its state.");
                const win_update::Handle lock(win_update::lockFile(QDir::toNativeSeparators(state.next()).toStdWString()));
                require(bool(lock), "Could not hold the trial state open during recovery.");
                const auto attempted = host.close();
                until([&] { return attempted.isReady(); }, "The failed deferral did not settle.");
                require(!attempted.tryResult()->hasValue() && host.closePhase() == ClosePhase::Open && host.kernel,
                        "A failed trial deferral allowed irreversible workspace cleanup.");
            }
            close();
            require(readFile(sessionFile) == broken, "Workspace recovery rewrote the invalid file.");
            require(checked(DesktopSelection(extensions::Catalog::defaultRoot()).requested()) == requestedDesktop,
                    "Workspace recovery changed the saved desktop preference.");
            return;
        }
        require(!host.workspaceOpeningError(), "The staged workspace unexpectedly entered recovery.");
        std::cerr << "Showing staged desktop\n";
        checked(host.showDesktop([] {}));
        checked(host.confirmDesktopStartup());
        std::cerr << "Applying initial workspace\n";
        const auto initial = await(host.applyInitial().settled);
        require(initial->value().outcome == loader::PlanOutcome::Applied && initial->value().errors.empty(),
                "Opening the default workspace failed.");
        verifyPublishedContracts(host);
        verifyInventory(host);
        if (test == StagedCase::DesktopLifecycle) {
            checked(host.confirmBundledStartup());
            exerciseDesktopLifecycle(host);
            verifyInventory(host);
        }
        if (test == StagedCase::LiveUpdate) {
            checked(host.confirmBundledStartup());
            exerciseLiveUpdate(host, reader);
            verifyInventory(host);
        }
        if (language) verifyLanguage(host, updatePackage, reader);
        checked(host.writeOutput("Staged plugin integration probe"));
        if (test == StagedCase::ConfigurationArchive) archive = exerciseConfigurationArchive(host, workspace);
        if (test == StagedCase::HistoricalOutput)
            exerciseOutputArchive(host, workspace, reader ? OutputArchivePhase::HistoryRead : OutputArchivePhase::HistorySeed);
        if (test == StagedCase::PublicationArchive)
            exerciseOutputArchive(host, workspace, reader ? OutputArchivePhase::PublicationRead : OutputArchivePhase::PublicationSeed);
        if (notification) exerciseStagedNotification(host, workspace, *notification);
        const auto alreadyConfirmed = reader && !workspaceRecovery;
        for (const auto& candidate : candidates) verifyTrialBundle(host, candidate, data, alreadyConfirmed);
        if (!candidates.isEmpty() && !alreadyConfirmed) {
            require(host.selectedBundles() == BundleLaunch::Trial, "The workbench did not mount the pending bundle.");
            checked(host.confirmBundledStartup());
            require(host.selectedBundles() == BundleLaunch::Confirmed, "The ready workbench did not promote its trial.");
        }
    } catch (const std::exception& error) {
        std::cerr << "Staged workbench: " << error.what() << '\n';
        try { close(); }
        catch (const std::exception& error) { std::cerr << "Cleanup: " << error.what() << '\n'; }
        throw;
    }
    std::cerr << "Closing staged workbench\n";
    close();
    if (archive) verifyClosedConfigurationArchive(*archive, workspace);
    if (notification) cleanupStagedNotification(workspace, *notification);
}

/** @brief 复制独立装配的系统目录，不跟随符号链接。 */
void copySystem(const QDir& source, const QDir& destination)
{
    QDirIterator entries(source.absoluteFilePath("system"), QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (entries.hasNext()) {
        const auto input = entries.next();
        const auto output = QFileInfo(destination.absoluteFilePath(source.relativeFilePath(input)));
        require(destination.mkpath(output.absolutePath()) && QFile::copy(input, output.absoluteFilePath()),
                "Could not copy a staged runtime artifact.");
    }
}

/** @brief 修改临时安装副本的固定摘要，核验载入时确实拒绝不匹配。 */
void verifyPinnedDigest(const QDir& runtime)
{
    QFile profileFile(runtime.absoluteFilePath("system/packages/profile.json"));
    require(profileFile.open(QIODevice::ReadOnly), "The v2 profile was not staged.");
    auto profile = QJsonDocument::fromJson(profileFile.readAll()).object();
    profileFile.close();
    auto pins = profile.value("bundles").toArray();
    bool changed = false;
    for (auto pin = pins.begin(); pin != pins.end(); ++pin) {
        auto object = pin->toObject();
        if (object.value("role") != "desktop") continue;
        object["sha256"] = QString(64, '0');
        *pin = object;
        changed = true;
    }
    require(changed, "Could not find the desktop pin in the v2 profile.");
    profile["bundles"] = pins;
    const auto bytes = QJsonDocument(profile).toJson();
    require(profileFile.open(QIODevice::WriteOnly | QIODevice::Truncate) && profileFile.write(bytes) == bytes.size() &&
            profileFile.flush(), "Could not write the isolated mismatched v2 profile.");
    profileFile.close();
    const auto rejected = checked(ProductProfile::read(runtime.absolutePath()));
    const auto packages = rejected.load(checked(rejected.logs()));
    require(!packages.hasValue() && packages.error().phase == "WORKBENCH_PRODUCT_PROFILE_INVALID",
            "The launcher accepted a package whose digest differed from its release pin.");
}

/** @brief 验证预装更新的单次试用、确认、损坏及独立回退。 */
void verifyOverlayState(const QString& installation)
{
    QTemporaryDir data;
    require(data.isValid(), "Could not create the isolated bundled state.");
    const auto profile = checked(ProductProfile::read(installation));
    const auto logs = checked(profile.logs());
    require(logs.updateSource && !logs.workbenchVersion.isEmpty() && !logs.workbenchContract.isEmpty(),
            "The staged logs package must declare its official source and Workbench compatibility.");
    const auto candidate = QDir(installation).filePath("system/packages/plugin_runtime_desktop_logs.pluginpkg");
    auto current = logs;
    current.version = "0.0.0";
    current.packageHash = QString(64, 'a');
    BundledUpdateSetup request{logs.moduleId, candidate, logs.packageHash, current.packageHash,
        *logs.updateSource, logs.workbenchVersion, logs.workbenchContract};
    const auto open = [&] {
        return std::make_unique<BundleOverlays>(data.path(), installation, logs.workbenchContract);
    };
    const auto staging = open();
    auto invalid = request;
    invalid.installedHash = QString(64, 'b');
    require(!staging->stage(invalid, current).hasValue(), "A stale reviewed digest was accepted.");
    invalid = request;
    ++invalid.source.repositoryId;
    require(!staging->stage(invalid, current).hasValue(), "An unapproved release repository was accepted.");
    invalid = request;
    invalid.workbenchContract.append('9');
    require(!staging->stage(invalid, current).hasValue(), "An incompatible Release descriptor was accepted.");
    invalid = request;
    invalid.sha256 = QString(64, 'c');
    require(!staging->stage(invalid, current).hasValue(), "A mismatched package digest was accepted.");

    checked(staging->stage(request, current));
    auto trial = open();
    const auto selected = checked(trial->select(BundleLaunch::Trial));
    require(selected.size() == 1 && selected.front().packageHash == logs.packageHash &&
            QFile::exists(selected.front().manifestPath) && !trial->messages().isEmpty(), "The candidate was not selected.");
    require(checked(open()->select(BundleLaunch::Trial)).isEmpty(), "A concurrent launch also acquired the trial.");
    // 未收到就绪回执就销毁进程所有者会留下试用标记。
    trial.reset();
    require(checked(open()->select(BundleLaunch::Trial)).isEmpty(), "An interrupted trial was attempted again.");

    checked(staging->stage(request, current));
    trial = open();
    require(checked(trial->select(BundleLaunch::Trial)).size() == 1, "A verified retry was not selected.");
    checked(trial->confirm());
    auto confirmed = open();
    const auto active = checked(confirmed->select(BundleLaunch::Confirmed));
    require(active.size() == 1 && active.front().packageHash == logs.packageHash, "The ready trial was not promoted.");
    require(checked(open()->select(BundleLaunch::Installer)).isEmpty(), "Installer fallback loaded a user overlay.");

    const auto packages = checked(profile.load(logs));
    const auto next = std::find_if(packages.cbegin(), packages.cend(), [](const auto& package) {
        return package.moduleId == workspaceExtensionsModuleId;
    });
    require(next != packages.cend() && next->updateSource, "The staged extension manager has no official release identity.");
    current = *next;
    current.version = "0.0.0";
    current.packageHash = QString(64, 'd');
    const auto manager = QDir(installation).filePath("system/packages/plugin_runtime_workspace_extensions.pluginpkg");
    const BundledUpdateSetup managerRequest{next->moduleId, manager, next->packageHash, current.packageHash,
        *next->updateSource, next->workbenchVersion, next->workbenchContract};
    checked(staging->stage(managerRequest, current));
    trial = open();
    require(checked(trial->select(BundleLaunch::Trial)).size() == 2, "A second role could not join the last confirmed set.");
    checked(trial->reject());
    const auto recovered = checked(open()->select(BundleLaunch::Confirmed));
    require(recovered.size() == 1 && recovered.front().packageHash == logs.packageHash,
            "Rejecting another role removed the last known good package.");

    checked(staging->stage(managerRequest, current));
    require(QFile::remove(QFileInfo(active.front().manifestPath).dir().filePath("package.pluginpkg")),
            "Could not simulate a damaged confirmed archive in the isolated test state.");
    trial = open();
    require(!trial->select(BundleLaunch::Trial).hasValue() && trial->failedModule() == logs.moduleId,
            "A failed overlay inspection did not identify the confirmed module.");
    checked(trial->reject(trial->failedModule()));
    require(checked(open()->select(BundleLaunch::Confirmed)).isEmpty(), "The failed confirmed pin was retained.");
    trial = open();
    const auto remaining = checked(trial->select(BundleLaunch::Trial));
    require(remaining.size() == 1 && remaining.front().moduleId == next->moduleId,
            "Recovery discarded an unrelated pending trial.");
    checked(trial->confirm());
    auto baseline = logs;
    baseline.version = "0.0.0";
    baseline.packageHash = request.installedHash;
    checked(staging->stage(request, baseline));
    trial = open();
    require(checked(trial->select(BundleLaunch::Trial)).size() == 2,
            "Retrying the intact package did not repair its missing cached archive.");
    checked(trial->confirm());
}

/** @brief 验证多个预装角色合并试用和共同确认。 */
void verifyOverlayBatch(const QString& installation)
{
    QTemporaryDir data;
    require(data.isValid(), "Could not create the isolated bundle update state.");
    const auto profile = checked(ProductProfile::read(installation));
    const auto contract = checked(profile.logs()).workbenchContract;
    const auto open = [&] { return std::make_unique<BundleOverlays>(data.path(), installation, contract); };
    const auto stage = [&](ProductRole role) {
        const auto& slot = profile.plugin(role);
        const auto candidate = checked(profile.package(role));
        auto current = candidate;
        current.version = "0.0.0";
        current.packageHash = QString(64, 'a');
        require(candidate.updateSource.has_value(), "The candidate must declare its update source.");
        checked(open()->stage({slot.moduleId, QDir(installation).filePath("system/packages/" + slot.archive),
            candidate.packageHash, current.packageHash, *candidate.updateSource, candidate.workbenchVersion,
            contract}, current));
    };
    const auto& logs = profile.plugin(ProductRole::Logs).moduleId;
    const auto& manager = profile.plugin(ProductRole::Extensions).moduleId;
    const auto& desktop = profile.plugin(ProductRole::Desktop).moduleId;
    stage(ProductRole::Logs);
    QDirIterator files(data.path(), {"state.json"}, QDir::Files, QDirIterator::Subdirectories);
    require(files.hasNext(), "No state file was written for the staged plugin.");
    QSaveFile state(files.next());
    const auto legacy = QJsonDocument(QJsonObject{{"formatVersion", 1}, {"confirmed", QJsonObject{}},
        {"pendingModule", logs}, {"pendingHash", checked(profile.logs()).packageHash}, {"testing", false}}).toJson();
    require(state.open(QIODevice::WriteOnly) && state.write(legacy) == legacy.size() && state.commit(),
            "Could not write the single-candidate state from the previous version.");
    stage(ProductRole::Extensions);
    stage(ProductRole::Desktop);

    auto firstLaunch = open();
    const auto first = checked(firstLaunch->select(BundleLaunch::Trial));
    require(first.size() == 3 && firstLaunch->isTrying(logs) && firstLaunch->isTrying(manager) &&
            firstLaunch->isTrying(desktop), "A normal startup did not select all three staged modules.");
    require(checked(open()->select(BundleLaunch::Trial)).isEmpty(), "A concurrent launch accessed the active batch.");
    require(checked(firstLaunch->reject(manager)), "A failed module prevented recovery of the other staged modules.");

    auto recovery = open();
    const auto remaining = checked(recovery->select(BundleLaunch::Trial));
    require(remaining.size() == 2 && recovery->isTrying(logs) && recovery->isTrying(desktop) &&
            !recovery->isTrying(manager), "Recovery retried the failed plugin or lost another candidate.");
    checked(recovery->defer());
    stage(ProductRole::Extensions);

    auto restart = open();
    require(checked(restart->select(BundleLaunch::Trial)).size() == 3, "Deferred updates were not retained for one restart.");
    checked(restart->confirm());
    auto subsequent = open();
    require(checked(subsequent->select(BundleLaunch::Trial)).size() == 3 &&
            subsequent->selected() == BundleLaunch::Confirmed, "The ready batch was not confirmed together.");
}

/** @brief 装配构建配置选定的运行库与场景专属归档，保留失败文件和具体原因。 */
void stageDependencies(const QDir& runtime, const QString& listPath)
{
    QFile list(listPath);
    if (!list.open(QIODevice::ReadOnly))
        throw std::runtime_error("Could not open " + listPath.toStdString() + ": " + list.errorString().toStdString());
    const auto libraries = QString::fromUtf8(list.readAll()).split('\n', Qt::SkipEmptyParts);
    require(list.error() == QFileDevice::NoError && !libraries.isEmpty(), "Could not read the runtime library list.");
    for (const auto& path : libraries) {
        QFile input(path);
        if (!input.copy(runtime.filePath(QFileInfo(path).fileName())))
            throw std::runtime_error("Could not stage " + path.toStdString() + ": " + input.errorString().toStdString());
    }
}

/** @brief 在隔离安装目录中运行测试，两个子进程结束后才删除它们共用的目录。 */
void verifyStagedRuntime(const QStringList& arguments, const StagedCaseMode& test, const QString& updatePackage)
{
    require(arguments.size() >= 4, "Specify the composed runtime root, Qt platform plugin and dependency libraries.");
    QTemporaryDir scratch;
    require(scratch.isValid(), "Could not create the isolated runtime.");
    const QDir runtime(scratch.path());
    const auto workspace = runtime.filePath("workspace");
    require(runtime.mkdir("workspace"), "Could not create the isolated workspace.");
    copySystem(QDir(arguments.at(1)), runtime);
    QString candidate;
    std::optional<QTemporaryDir> trialProfile;
    if (test.test == StagedCase::Trial || test.test == StagedCase::VersionedLogsTrial || test.test == StagedCase::Language ||
        test.test == StagedCase::ConfirmedLogsRecovery || test.test == StagedCase::WorkspaceRecovery ||
        test.test == StagedCase::LiveUpdate) {
        QStandardPaths::setTestModeEnabled(true);
        const auto testData = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        require(!testData.isEmpty() && QDir().mkpath(testData), "The Qt test profile base is unavailable.");
        const auto base = QDir(testData).canonicalPath();
        require(!base.isEmpty(), "Could not resolve the Qt test profile base.");
        trialProfile.emplace(QDir(base).filePath("PluginRuntime-Bundles-" + QString(32, QLatin1Char('X'))));
        require(trialProfile->isValid(), "Could not create the isolated bundle trial profile.");
        if (test.test == StagedCase::VersionedLogsTrial || test.test == StagedCase::Language) {
            candidate = runtime.filePath("candidate.pluginpkg");
            require(QFile::copy(updatePackage, candidate), "Could not copy the prebuilt archive.");
        }
    }
    const QFileInfo exe(QCoreApplication::applicationFilePath());
    const auto probe = runtime.filePath(exe.fileName());
    require(QFile::copy(exe.absoluteFilePath(), probe), "Could not stage the probe.");
    const QFileInfo offscreen(arguments.at(2));
    const auto platforms = runtime.filePath("platforms");
    require(runtime.mkdir("platforms") && QFile::copy(offscreen.absoluteFilePath(), QDir(platforms).filePath(offscreen.fileName())),
            "Could not stage the Qt offscreen platform plugin.");
    stageDependencies(runtime, arguments.at(3));
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("QT_QPA_PLATFORM", "offscreen");
    environment.insert("QT_QPA_PLATFORM_PLUGIN_PATH", platforms);
    environment.insert("QT_PLUGIN_PATH", runtime.absolutePath());
    // 冷启动使用新进程，避免复用第一阶段的内存状态。
    const auto phases = test.reopen ? QStringList{"seed", "read"} : QStringList{"seed"};
    for (const auto& phase : phases) {
        QProcess child;
        child.setProcessEnvironment(environment);
        child.setWorkingDirectory(runtime.absolutePath());
        child.setProcessChannelMode(QProcess::MergedChannels);
        child.setProgram(probe);
        QStringList childArguments{"--probe-child", QLatin1String(test.argument), workspace, phase};
        if (trialProfile) childArguments << candidate << trialProfile->path();
        child.setArguments(childArguments);
        child.start();
        require(child.waitForStarted(5000), "The staged workbench process could not start.");
        if (!child.waitForFinished(test.processSeconds * 1000)) {
            child.kill();
            child.waitForFinished(5000);
            throw std::runtime_error("The staged workbench process did not close: " + child.readAll().toStdString());
        }
        if (child.exitStatus() != QProcess::NormalExit || child.exitCode() != 0)
            throw std::runtime_error("The staged workbench failed during " + phase.toStdString() + " with exit code " +
                                     std::to_string(child.exitCode()) + ": " + child.readAll().toStdString());
        if (test.test == StagedCase::Language) std::cout << child.readAllStandardOutput().toStdString();
        // 只向 JUnit 转交核对过的计数和身份，隔离工作台的完整输出仅用于定位失败。
        if (test.test == StagedCase::LiveUpdate || test.test == StagedCase::DesktopLifecycle) {
            for (const auto& line : child.readAll().split('\n'))
                if (line.startsWith("M3-06 ")) std::cout << line.trimmed().toStdString() << '\n';
        }
    }
    if (trialProfile) require(trialProfile->remove(), "Could not clean the isolated profile after the trial processes exited.");
    verifyPinnedDigest(runtime);
}
}

/** @brief 先隔离 Windows 登录会话，再分派准备、热运行和冷启动检查。 */
int main(int argc, char** argv)
{
    if (const auto status = plugin_runtime::test::isolatedWorkbenchSession(argc, argv)) return *status;
    try {
        const auto mode = argc >= 2 ? std::string(argv[1]) : std::string{};
        if (argc == 3 && mode == "--configuration-external-write") {
            const QCoreApplication app(argc, argv);
            QSaveFile file(app.arguments().at(2));
            const QByteArray bytes(privateDisk);
            require(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit(),
                    "Could not write the configuration fixture.");
            std::cout << QCoreApplication::applicationPid() << '\n';
        } else if ((argc == 5 || argc == 7) && mode == "--probe-child") {
            qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& message) {
                std::cerr << message.toStdString() << '\n';
            });
            std::cerr << "Starting staged Qt application\n";
            const QApplication app(argc, argv);
            if (app.platformName() == "offscreen")
                QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR") + "/Fonts/msyh.ttc");
            std::cerr << "Staged Qt application initialized\n";
            const auto arguments = app.arguments();
            const auto* test = stagedCase(arguments.at(2));
            require(test != nullptr, "Unknown staged workbench test.");
            runStagedWorkbench(test->test, arguments.at(3), arguments.at(4) == "read", arguments.value(5), arguments.value(6));
        } else {
            const QCoreApplication app(argc, argv);
            auto arguments = app.arguments();
            if (arguments.size() == 3 && arguments.at(1) == "--overlay-state") {
                verifyOverlayState(arguments.at(2));
                verifyOverlayBatch(arguments.at(2));
            } else {
                const auto* test = arguments.size() >= 2 ? stagedCase(arguments.at(1)) : nullptr;
                if (test) arguments.removeAt(1);
                QString updatePackage;
                if (test && (test->test == StagedCase::VersionedLogsTrial || test->test == StagedCase::Language)) {
                    require(arguments.size() >= 5, "Specify a prebuilt candidate archive and a composed runtime.");
                    updatePackage = arguments.takeAt(1);
                }
                verifyStagedRuntime(arguments, test ? *test : stagedCases[0], updatePackage);
            }
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
