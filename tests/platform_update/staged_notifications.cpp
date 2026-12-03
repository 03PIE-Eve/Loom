/** Exercises archived notifications using the launcher and three installed plugin packages. */
#include "staged_notifications.hpp"
#include "workbench.hpp"
#include <plugin_runtime/ui/notifications.hpp>
#include <plugin_runtime/ui/output.hpp>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QListView>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <algorithm>
#include <iostream>
#include <optional>
#include <stdexcept>

namespace {
using namespace plugin_runtime;
using workbench::Workbench;

void require(bool condition, const char* description)
{
    if (!condition) throw std::runtime_error(description);
}

class ArchiveFaultToasts final : public QObject {
public:
    explicit ArchiveFaultToasts(QCoreApplication* application) : QObject(application)
    {
        application->installEventFilter(this);
    }

    void verify(QWidget* window) const
    {
        require(window_ == window && expected_.has_value(), "The archive warning was not observed on the bell.");
        if (shown_ != *expected_)
            throw std::runtime_error("Archive toast count was " + std::to_string(shown_) +
                                     "; expected " + std::to_string(*expected_) + ".");
    }

protected:
    bool eventFilter(QObject* receiver, QEvent* event) override
    {
        if (event->type() == QEvent::ToolTipChange && !expected_ && receiver->objectName() == "PluginRuntimeShowNotifications") {
            auto* bell = qobject_cast<QToolButton*>(receiver);
            if (bell && bell->toolTip().contains("1 unread")) {
                // The first archive poll may publish while the workbench is still opening.
                window_ = bell->window();
                const bool visible = window_->isVisible();
                expected_ = visible && !window_->property("PluginRuntimeReducedMotion").toBool() &&
                    !window_->property("PluginRuntimeDoNotDisturb").toBool() ? 1 : 0;
                if (!visible) std::cerr << "Archive warning was published before the window became visible.\n";
            }
        }
        if (event->type() == QEvent::Show && receiver->objectName() == "ElaMessageBar") {
            const auto* toast = qobject_cast<QWidget*>(receiver);
            if (toast && toast->parentWidget() == window_) ++shown_;
        }
        return false;
    }

private:
    QPointer<QWidget> window_;
    std::optional<int> expected_;
    int shown_ = 0;
};

QPointer<ArchiveFaultToasts> faultToasts;

template<class T>
T checked(Result<T> result)
{
    if (!result.hasValue()) throw std::runtime_error(result.error().phase + " " + result.error().message);
    return std::move(result).value();
}

void checked(Result<void> result)
{
    if (!result.hasValue()) throw std::runtime_error(result.error().phase + " " + result.error().message);
}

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

template<class T>
ServiceRef<T> publishedService(Workbench& host, const char* name)
{
    const auto services = checked(host.kernel->services().snapshot());
    const auto binding = std::find_if(services.cbegin(), services.cend(), [name](const auto& candidate) {
        return candidate.key.name == name && candidate.state == BindingState::Published;
    });
    require(binding != services.cend(), name);
    return checked(host.kernel->services().find<T>(binding->key));
}

QWidget* workbenchWindow()
{
    QWidget* result = nullptr;
    until([&] {
        for (auto* window : QApplication::topLevelWidgets()) {
            if (window->isVisible() && window->findChild<QToolButton*>("PluginRuntimeShowNotifications")) {
                result = window;
                return true;
            }
        }
        return false;
    }, "The installed desktop did not show its notification control.");
    return result;
}

template<class T>
T* child(QWidget* window, const char* name)
{
    auto* result = window->findChild<T*>(QLatin1String(name));
    require(result != nullptr, name);
    return result;
}

QDir fallbackLogs(const QString& workspace)
{
    const auto appData = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const auto key = QCryptographicHash::hash(QFileInfo(workspace).absoluteFilePath().toUtf8(), QCryptographicHash::Sha256).toHex();
    require(!appData.isEmpty(), "The isolated application data directory is unavailable.");
    return QDir(QDir(appData).filePath("logs/" + QString::fromLatin1(key)));
}

void seedNotifications(Workbench& host, QWidget* window, const ServiceRef<ui::NotificationService>& notifications)
{
    child<QAction>(window, "PluginRuntimeOpenSettings")->trigger();
    auto* toggle = child<QWidget>(window, "PluginRuntimeSettingsDoNotDisturb");
    QTest::keyClick(toggle, Qt::Key_Space);
    until([&] { return window->property("PluginRuntimeDoNotDisturb").toBool(); },
          "The installed desktop did not mute its notifications.");

    const auto output = host.desktop()->output();
    require(bool(output), "The installed desktop did not provide its output service.");
    const auto runtime = checked(host.kernel->registerPlugin("staged-history-notifier", [notifications, output](Context context) {
        checked(notifications.withService([&](ui::NotificationService& service) {
            checked(service.post(context, {ui::NotificationLevel::Warning, "archived-read", OperationId{17}}));
            checked(service.post(context, {ui::NotificationLevel::Error, "archived-unread", OperationId{18}}));
        }));
        checked(output->write(context, u8"通知", "channel-is-not-a-notification", ui::OutputLevel::Error));
        return completedTask();
    }));
    const auto instance = checked(host.kernel->mount(runtime));
    const auto ready = instance.ready();
    until([&] { return ready.isReady(); }, "The notification fixture did not publish its messages.");
    checked(*ready.tryResult());
}

void exerciseHistory(Workbench& host, QWidget* window, bool seed)
{
    const auto notifications = publishedService<ui::NotificationService>(host, workbench::notificationsService);
    if (seed) seedNotifications(host, window, notifications);
    else require(!window->property("PluginRuntimeDoNotDisturb").toBool(), "The reader must start with unmuted notifications.");

    child<QToolButton>(window, "PluginRuntimeShowNotifications")->click();
    auto* list = child<QListView>(window, "PluginRuntimeNotificationList");
    until([&] { return list->model()->rowCount() == 2; }, "The notification center did not show its two archived notices.");
    const auto newest = list->model()->index(0, 0);
    const auto oldest = list->model()->index(1, 0);
    require(newest.data().toString().contains("archived-unread") && oldest.data().toString().contains("archived-read"),
            "Notification order or selection incorrectly included an ordinary output record.");
    if (!seed) {
        require(newest.data().toString().contains("Unread") && !oldest.data().toString().contains("Unread"),
                "The persisted read state was not restored.");
        require(window->findChildren<QWidget*>("ElaMessageBar").isEmpty(), "Restoring archived notifications replayed toasts.");
        checked(notifications.withService([](ui::NotificationService& service) {
            require(checked(service.snapshot()).empty(), "Restoring archived notifications replayed live notices.");
        }));
    }

    list->setCurrentIndex(seed ? oldest : newest);
    const auto run = list->currentIndex().data(Qt::UserRole + 3).toString();
    require(!run.isEmpty(), "The notification lost its originating run.");
    auto* open = child<QPushButton>(window, "PluginRuntimeNotificationOpenLog");
    require(open->isEnabled(), "The selected notification has no log actions.");
    open->click();

    const auto source = child<QComboBox>(window, "PluginRuntimeOutputRun");
    const auto output = child<QPlainTextEdit>(window, "WorkbenchHostOutput");
    until([&] {
        return source->currentData().toString() == run &&
            output->textCursor().selectedText().contains(seed ? "archived-read" : "archived-unread");
    }, "Opening the notification did not select its exact archived log record.");
    if (!seed) require(source->currentIndex() != 0, "Historical notification opened the current run.");
}

void exerciseFault(Workbench& host, QWidget* window, const QString& workspace)
{
    const auto archiveService = publishedService<ui::detail::DesktopArchiveHandle>(host, workbench::desktopLogServiceKey);
    const auto logs = fallbackLogs(workspace);
    const auto runs = logs.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    checked(archiveService.withService([&](const ui::detail::DesktopArchiveHandle& archive) {
        require(archive && archive->directory() == logs.absolutePath() && runs.size() == 1 && runs.front() == archive->currentRun(),
                "The logs plugin did not open the isolated fallback archive.");
    }));
    checked(host.writeOutput("trigger archive fault", ui::OutputLevel::Info));
    auto* bell = child<QToolButton>(window, "PluginRuntimeShowNotifications");
    until([&] { return bell->accessibleName().contains("1 unread"); }, "The fallback archive warning did not reach the notification bell.");
    require(bool(faultToasts), "The archive toast observer was not installed before opening the workspace.");
    faultToasts->verify(window);

    bell->click();
    auto* status = child<QLabel>(window, "PluginRuntimeNotificationArchiveStatus");
    require(status->isVisible() && status->text().contains("Logs are stored in"),
            "The notification center did not display the fallback archive location.");
    child<QPushButton>(window, "PluginRuntimeNotificationMarkRead")->click();
    require(bell->accessibleName().contains("0 unread"), "Mark read left the archive warning unread.");
    const auto timers = child<QWidget>(window, "PluginRuntimeNotificationCenter")->findChildren<QTimer*>(QString(), Qt::FindDirectChildrenOnly);
    require(timers.size() == 1, "The notification center has no unique archive poll timer.");
    QObject watch;
    int polls = 0;
    QObject::connect(timers.front(), &QTimer::timeout, &watch, [&] { ++polls; });
    checked(host.writeOutput("still usable", ui::OutputLevel::Info));
    until([&] { return polls >= 3; }, "The fallback archive did not continue polling.");
    until([&] { return window->findChildren<QWidget*>("ElaMessageBar").isEmpty(); }, "The archive toast did not retire.");
    faultToasts->verify(window);
    require(status->isVisible() && bell->accessibleName().contains("0 unread"),
            "The archived warning was repeated or its status was lost after another write.");
}
} // namespace

void prepareStagedNotification(const QString& workspace, StagedNotification mode)
{
    if (mode != StagedNotification::Fault) return;
    require(!fallbackLogs(workspace).exists(), "The isolated fallback root already exists.");
    const QFileInfo marker(QDir(workspace).filePath(".workbench"));
    require(!marker.exists() && !marker.isSymLink(), "The isolated workspace already has an archive path.");
    QSaveFile blocker(marker.absoluteFilePath());
    const QByteArray bytes("test fixture blocks the project log directory");
    require(blocker.open(QIODevice::WriteOnly) && blocker.write(bytes) == bytes.size() && blocker.commit(),
            "Could not block the primary archive to test fallback.");
    faultToasts = new ArchiveFaultToasts(QCoreApplication::instance());
}

void exerciseStagedNotification(plugin_runtime::workbench::Workbench& host, const QString& workspace, StagedNotification mode)
{
    auto* window = workbenchWindow();
    if (mode == StagedNotification::Fault) exerciseFault(host, window, workspace);
    else exerciseHistory(host, window, mode == StagedNotification::Seed);
}

void cleanupStagedNotification(const QString& workspace, StagedNotification mode)
{
    if (mode != StagedNotification::Fault) return;
    auto logs = fallbackLogs(workspace);
    const auto runs = logs.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    require(runs.size() == 1, "The fault test did not leave one run to clean up.");
    QDir run(logs.filePath(runs.first()));
    require(!run.exists("active.lock"), "The fallback archive was not finalized on close.");
    for (const auto& file : run.entryList(QDir::Files))
        require(run.remove(file), "Could not remove a fallback test artifact.");
    require(logs.rmdir(runs.first()) && QDir().rmdir(logs.absolutePath()), "Could not remove the isolated fallback test directories.");
}
