/** @file main.cpp
 * @brief 选择桌面工作区，驱动宿主启动、关闭和 Qt 事件循环。
 */
#include "workbench.hpp"
#include "host_controls.hpp"
#include "brand.hpp"
#include "distribution_identity.hpp"
#include "desktop_selection.hpp"
#include "desktop_text.hpp"
#include "platform_update.hpp"
#include "startup_result.hpp"
#include "uninstall_data.hpp"
#include "workspace_extension_contract.hpp"
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>
#include <QProcess>
#include <QStandardPaths>
#include <QSessionManager>
#include <QTimer>
#include <cstring>
#include <iostream>
#ifdef Q_OS_WIN
#include "workspace_wake.hpp"
#endif

using namespace plugin_runtime;

namespace {
/** @brief 用户提供的清单和业务错误可能含私有路径和内容。归档只记录固定的阶段名称和说明。 */
const char* startupDiagnostic(const ErrorInfo& error)
{
    static constexpr const char* known[] = {
        "QT_MANIFEST_READ_FAILED",
        "QT_MODULE_INCOMPATIBLE",
        "QT_MANIFEST_INVALID",
        "QT_MODULE_PREFLIGHT_FAILED",
        "WORKBENCH_RESERVED_PLUGIN",
        "WORKBENCH_PRODUCT_PROFILE_INVALID",
        "WORKBENCH_BUNDLE_UPDATE_INVALID",
        "WORKBENCH_BUNDLE_STATE_UNAVAILABLE",
        "WORKBENCH_PRODUCT_SERVICE_LOAD_FAILED",
        "WORKBENCH_DESKTOP_MANIFEST_MISSING",
        "WORKBENCH_DESKTOP_LIBRARY_MISSING",
        "WORKBENCH_DESKTOP_IDENTITY_INVALID",
        "WORKBENCH_DESKTOP_HASH_INVALID",
        "WORKBENCH_DESKTOP_INCOMPATIBLE",
        "WORKBENCH_DESKTOP_LOAD_FAILED",
        "WORKBENCH_DESKTOP_ACTIVATION_FAILED",
        "WORKBENCH_SELECTED_DESKTOP_FAILED",
    };
    for (const auto* code : known)
        if (error.phase == code) return code;
    return "WORKBENCH_STARTUP_FAILED";
}

/** @brief 将平台错误码和可用的操作标识附到对应日志事件。 */
bool recordFailure(const workbench::Workbench& host, const ErrorInfo& error, const QString& summary, const char* code)
{
    ui::OutputDiagnostic diagnostic{{}, code};
    if (error.operation.valid())
        diagnostic.operation = error.operation;
    const auto text = plugin_runtime::startupText("startup.errorCode").arg(summary).arg(static_cast<int>(error.code));
    const auto written = host.writeOutput(text.toStdString(), ui::OutputLevel::Error, std::move(diagnostic));
    if (!written.hasValue()) std::cerr << QApplication::applicationDisplayName().toStdString() << " [" << code << "]: " << text.toStdString() << '\n';
    return written.hasValue();
}

/** @brief stderr 保留分阶段关闭错误和清理原因。 */
void printCloseFailure(const ErrorInfo& error)
{
    std::cerr << QApplication::applicationDisplayName().toStdString() << " [" << (error.phase.empty() ? "WORKBENCH_CLOSE_FAILED" : error.phase) << "]: "
              << error.message << '\n';
    for (const auto& cause : error.causes) printCloseFailure(cause);
}
}

/** @brief 按命令行和随附清单选择模块，若关闭时保存失败则维持事件循环以便重试。 */
int main(int argc, char** argv)
{
    if (argc == 2 && std::strcmp(argv[1], "--uninstall-local-data") == 0) {
        QCoreApplication cleanup(argc, argv);
        cleanup.setApplicationName(QLatin1String(workbench::distribution::dataDirectory));
        return workbench::uninstallLocalData(PLUGIN_RUNTIME_PRODUCT_VERSION);
    }
    QApplication application(argc, argv);
    const auto workbenchPresence = workbench::enterWorkbench();
    if (!workbenchPresence) return EXIT_FAILURE;
    application.setApplicationName(QLatin1String(workbench::distribution::dataDirectory));
    application.setApplicationVersion(QStringLiteral(PLUGIN_RUNTIME_PRODUCT_VERSION));
    const auto data = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    workbench::applyBrand(application, QDir(application.applicationDirPath() + "/system/branding"),
                          QDir(data + "/branding"));
    application.setQuitOnLastWindowClosed(false);
    QCommandLineParser cli;
    cli.setApplicationDescription(plugin_runtime::startupText("startup.workbench").arg(application.applicationDisplayName()));
    cli.addHelpOption();
    cli.addOption({{"m", "module"}, plugin_runtime::startupText("startup.optionalTrustedExternalQtUIModuleManifest"), "module.json"});
    cli.addOption({{"w", "workspace"}, plugin_runtime::startupText("startup.writableWorkbenchDataDirectory"), plugin_runtime::startupText("startup.directory")});
    cli.addOption({"exit-on-close", plugin_runtime::startupText("startup.exitOnClose")});
    cli.addOption({"safe-desktop", plugin_runtime::startupText("startup.startWithTheBundledDesktop")});
    const auto updateOption = [&](const QString& name) {
        QCommandLineOption option(name, QString{}, QStringLiteral("internal"));
        option.setFlags(QCommandLineOption::HiddenFromHelp);
        cli.addOption(option);
    };
    updateOption("update-ready-handle");
    updateOption("update-failed-handle");
    updateOption("update-recovery-handle");
    updateOption("update-expected-version");
    updateOption("bundle-fallback");
    cli.process(application);
    if (!cli.positionalArguments().isEmpty()) cli.showHelp(1);
    const auto updatedVersion = cli.value("update-expected-version");
    workbench::UpdatedWorkspace updated(cli.value("update-ready-handle"), cli.value("update-failed-handle"),
                                        cli.value("update-recovery-handle"), updatedVersion);
    QString updateResult;
    std::optional<QString> manifest;
    if (cli.isSet("module"))
        manifest = cli.value("module");
    const auto workspace = cli.isSet("workspace") ? cli.value("workspace")
        : QDir(data).filePath(manifest ? QStringLiteral(".") : QStringLiteral("platform-workspace"));
#ifdef Q_OS_WIN
    std::unique_ptr<workbench::WorkspaceWake> wake;
    if (!cli.isSet("exit-on-close")) {
        wake = std::make_unique<workbench::WorkspaceWake>(data, workspace);
        if (!wake->valid()) return EXIT_FAILURE;
        if (wake->existing()) return wake->signal() ? EXIT_SUCCESS : EXIT_FAILURE;
    }
#endif
    using workbench::BundleLaunch;
    const auto fallback = cli.value("bundle-fallback");
    const auto launch = fallback == QStringLiteral("installer") ? BundleLaunch::Installer :
        fallback == QStringLiteral("confirmed") ? BundleLaunch::Confirmed : BundleLaunch::Trial;
    workbench::Workbench host(cli.isSet("safe-desktop"), launch);
    int status = EXIT_SUCCESS;
    enum class Restart { None, Requested, WorkspaceRetry, Recovery, Update, BundleRecovery };
    auto restart = Restart::None;
    QString bundleFallback;
    std::unique_ptr<workbench::PlatformUpdateHandoff> handoff;
    std::unique_ptr<QMessageBox> recovery;
    std::unique_ptr<workbench::HostControls> controls;
    bool stopping = false;
    bool changingDesktop = false;
    const auto observeDelivery = [&application](const Task<void>& delivered) {
        plugin_runtime::detail::TaskAccess::observe(delivered, [&application](Task<void>::Snapshot receipt) {
            if (receipt->hasValue()) return;
            printCloseFailure(receipt->error());
            QMetaObject::invokeMethod(&application, [&application] { application.exit(EXIT_FAILURE); }, Qt::QueuedConnection);
        });
    };
    auto close = [&] {
        if (stopping) return;
        stopping = true;
        observeDelivery(host.close().thenOn(host.scheduler, [&](const Result<void>& outcome) {
            if (!outcome.hasValue()) {
                printCloseFailure(outcome.error());
                const auto view = host.desktop();
                if (status == EXIT_SUCCESS && host.closePhase() == workbench::ClosePhase::Open && (view || recovery || controls)) {
                    stopping = false;
                    restart = Restart::None;
                    handoff.reset();
                    recordFailure(host, outcome.error(), plugin_runtime::startupText("startup.couldNotCloseTheWorkspace"), "WORKBENCH_CLOSE_FAILED");
                    if (recovery) recovery->show();
                    else if (view) (void)view->cancelCloseRequest();
                    else controls->failure(outcome.error());
                    QMessageBox::warning(nullptr, plugin_runtime::startupText("startup.workspaceCouldNotClose"),
                                         QString::fromUtf8(outcome.error().message.c_str()));
                    return;
                }
                status = EXIT_FAILURE;
            }
            QTimer::singleShot(0, &application, [&, cleanupSucceeded = outcome.hasValue()] {
#ifdef Q_OS_WIN
                wake.reset();
#endif
                const auto stopped = host.scheduler->close();
                if (!stopped.hasValue()) status = EXIT_FAILURE;
                if (restart == Restart::Update) {
                    if (cleanupSucceeded && stopped.hasValue() && status == EXIT_SUCCESS) {
                        const auto launched = handoff->launch(QFileInfo(workspace).absoluteFilePath(),
                            manifest ? QFileInfo(*manifest).absoluteFilePath() : QString{}, cli.isSet("safe-desktop"));
                        if (!launched.hasValue()) status = EXIT_FAILURE;
                    }
                    if (status != EXIT_SUCCESS && application.platformName() == QStringLiteral("windows"))
                        QMessageBox::warning(nullptr, QApplication::applicationDisplayName(), plugin_runtime::startupText("startup.updateHandoffFailed"));
                }
                if (cleanupSucceeded && stopped.hasValue() &&
                    ((status == EXIT_SUCCESS && (restart == Restart::Requested || restart == Restart::WorkspaceRetry)) ||
                     restart == Restart::Recovery || restart == Restart::BundleRecovery)) {
                    QStringList args{"--workspace", QFileInfo(workspace).absoluteFilePath()};
                    if (cli.isSet("exit-on-close")) args.append("--exit-on-close");
                    if (manifest) args << "--module" << QFileInfo(*manifest).absoluteFilePath();
                    if (restart == Restart::Recovery || restart == Restart::WorkspaceRetry) {
                        if (restart == Restart::Recovery || cli.isSet("safe-desktop")) args.append("--safe-desktop");
                        if (!fallback.isEmpty()) args << "--bundle-fallback" << fallback;
                    }
                    if (restart == Restart::BundleRecovery) {
                        args << "--bundle-fallback" << bundleFallback;
                        if (cli.isSet("safe-desktop")) args.append("--safe-desktop");
                    }
                    if (!QProcess::startDetached(application.applicationFilePath(), args)) {
                        std::cerr << plugin_runtime::startupText("startup.couldNotRestartPluginRuntimeReopenItUsing").toStdString() << '\n';
                        status = EXIT_FAILURE;
                    }
                }
                application.exit(status);
            });
        }));
    };
    // 关窗只撤下桌面。用户显式退出、重启、系统关机和前台脚本继续共用完整关闭流程。
    const auto closeWindow = [&] {
        if (stopping || changingDesktop) return;
        if (!controls || application.isSavingSession()) { close(); return; }
        changingDesktop = true;
        QTimer::singleShot(0, &application, [&] {
            if (stopping) return;
            if (auto* modal = application.activeModalWidget()) {
                changingDesktop = false;
                if (const auto view = host.desktop()) (void)view->cancelCloseRequest();
                modal->raise();
                modal->activateWindow();
                return;
            }
            observeDelivery(host.stopDesktop().thenOn(host.scheduler, [&](const Result<void>& result) {
                changingDesktop = false;
                if (stopping) return;
                if (result.hasValue()) controls->background();
                else {
                    if (const auto view = host.desktop()) (void)view->cancelCloseRequest();
                    controls->failure(result.error());
                }
            }));
        });
    };
    const auto openWindow = [&] {
        if (stopping || changingDesktop) return;
        if (!host.desktopDetached()) {
            const auto shown = host.showDesktop(closeWindow);
            if (!shown.hasValue()) controls->failure(shown.error());
            else controls->restored();
            return;
        }
        changingDesktop = true;
        observeDelivery(host.resumeDesktop(closeWindow).thenOn(host.scheduler, [&](const Result<void>& result) {
            changingDesktop = false;
            if (stopping) return;
            if (!result.hasValue()) controls->failure(result.error());
            else controls->restored();
        }));
    };
#ifdef Q_OS_WIN
    if (wake) wake->listen([&] {
        if (stopping) return;
        if (controls) openWindow();
        else if (recovery) { recovery->showNormal(); recovery->raise(); recovery->activateWindow(); }
    });
#endif
    QObject::connect(&application, &QGuiApplication::commitDataRequest, &application,
                     [&](QSessionManager&) { close(); }, Qt::DirectConnection);
    host.restartRequested = [&] {
        if (!stopping && restart == Restart::None) { restart = Restart::Requested; close(); }
    };
    host.installPlatformUpdate = [&](const workbench::PlatformUpdateSetup& setup) {
        if (stopping || restart != Restart::None)
            return Result<void>::failure(makeError(ErrorCode::ContextClosing, "The workbench is already closing."));
        auto staged = workbench::PlatformUpdateHandoff::stage(setup);
        if (!staged.hasValue()) return Result<void>::failure(staged.error());
        handoff = std::move(staged).value();
        restart = Restart::Update;
        QTimer::singleShot(0, &application, close);
        return Result<void>::success();
    };
    host.platformUpdateResult = [&] { return std::exchange(updateResult, {}); };
    auto failed = [&](const ErrorInfo& error) {
        updated.notifyFailure();
        const auto code = startupDiagnostic(error);
        const auto text = QString::fromLatin1(code) + ": " + plugin_runtime::startupText(code);
        const bool recorded = recordFailure(host, error, text, code);
        if (host.failedBundle() && host.selectedBundles() != BundleLaunch::Installer) {
            const bool retryConfirmed = host.failedBundleIdentified() || host.selectedBundles() == BundleLaunch::Trial;
            auto rejected = host.rejectBundledStartup();
            bundleFallback = "installer";
            if (rejected.hasValue() && retryConfirmed) bundleFallback = rejected.value() ? "trial" : "confirmed";
            if (!rejected.hasValue()) std::cerr << rejected.error().message << '\n';
            restart = Restart::BundleRecovery;
        } else if (host.startupFailure() == workbench::StartupFailure::SelectedDesktop) {
            const auto reset = host.selection().recover();
            if (!reset.hasValue()) std::cerr << reset.error().message << '\n';
            restart = Restart::Recovery;
        }
        std::cerr << QApplication::applicationDisplayName().toStdString() << " [" << code << "]: " << error.message << '\n';
        status = EXIT_FAILURE;
        if (!recorded && restart != Restart::BundleRecovery && application.platformName() == QStringLiteral("windows")) {
            QMessageBox diagnostic(QMessageBox::Critical, QApplication::applicationDisplayName(), text, QMessageBox::Ok);
            diagnostic.setTextFormat(Qt::PlainText);
            diagnostic.exec();
        }
        QTimer::singleShot(0, &application, close);
    };
    observeDelivery(host.open(manifest, workspace).thenOn(host.scheduler, [&](const Result<void>& opened) {
        if (!opened.hasValue()) { failed(opened.error()); return; }
        if (const auto& error = host.workspaceOpeningError()) {
            constexpr char code[] = "WORKBENCH_WORKSPACE_OPEN_FAILED";
            auto text = plugin_runtime::startupText("startup.workspaceRecovery");
            const auto diagnostic = startupDiagnostic(*error);
            if (QLatin1String(diagnostic) != QLatin1String("WORKBENCH_STARTUP_FAILED"))
                text += QStringLiteral("\n\n") + plugin_runtime::startupText(diagnostic);
            recordFailure(host, *error, text, code);
            const auto workspacePath = QDir::toNativeSeparators(QDir(workspace).absolutePath());
            recovery = std::make_unique<QMessageBox>(QMessageBox::Warning, plugin_runtime::startupText("startup.workspaceRecoveryTitle"),
                text + QStringLiteral("\n\n") + workspacePath, QMessageBox::Retry | QMessageBox::Close);
            recovery->setTextFormat(Qt::PlainText);
            recovery->setDetailedText(QString::fromUtf8(error->message.c_str()));
            QObject::connect(recovery.get(), &QMessageBox::finished, &application, [&](int button) {
                if (button == QMessageBox::Retry && !stopping) restart = Restart::WorkspaceRetry;
                close();
            });
            recovery->show();
            updated.notifyRecovery();
            return;
        }
        auto shown = host.showDesktop(closeWindow);
        if (!shown.hasValue()) { failed(shown.error()); return; }
        QTimer::singleShot(0, &application, [&] {
            if (stopping) return;
            const auto desktop = host.confirmDesktopStartup();
            if (!desktop.hasValue()) { failed(desktop.error()); return; }
            const auto bundle = host.confirmBundledStartup();
            if (!bundle.hasValue()) { failed(bundle.error()); return; }
            if (!cli.isSet("exit-on-close"))
                controls = std::make_unique<workbench::HostControls>(host, openWindow, host.restartRequested, close);
            if (updated.notifyReady()) {
                updateResult = plugin_runtime::startupText("startup.updateSucceeded").arg(updatedVersion);
                if (application.platformName() == QStringLiteral("windows")) {
                    auto* message = new QMessageBox(QMessageBox::Information, QApplication::applicationDisplayName(),
                        updateResult, QMessageBox::Ok, QApplication::activeWindow());
                    message->setAttribute(Qt::WA_DeleteOnClose);
                    message->open();
                }
            }
            const auto summary = plugin_runtime::startupText("startup.couldNotApplyTheWorkspaceTarget");
            try {
                host.applyInitial().settled.thenOn(host.scheduler, [&, summary](const Result<loader::PlanReport>& result) {
                    if (!result.hasValue()) recordFailure(host, result.error(), summary, "WORKBENCH_TARGET_FAILED");
                    else for (const auto& error : result.value().errors) recordFailure(host, error, summary, "WORKBENCH_TARGET_FAILED");
                    if (auto view = host.desktop()) (void)view->refresh();
                });
            } catch (const workbench::StartupError& error) {
                recordFailure(host, error.detail, summary, "WORKBENCH_TARGET_FAILED");
            } catch (const std::exception& error) {
                recordFailure(host, makeError(ErrorCode::ActivationFailed, error.what()), summary, "WORKBENCH_TARGET_FAILED");
            }
        });
    }));
    return application.exec();
}
