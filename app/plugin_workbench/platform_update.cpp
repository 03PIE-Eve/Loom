#include "platform_update.hpp"
#include "platform_update_win.hpp"
#include "workspace_extension_contract.hpp"
#include "desktop_text.hpp"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVersionNumber>

namespace plugin_runtime::workbench {
namespace {
using namespace win_update;
const auto currentVersion = QStringLiteral(PLUGIN_RUNTIME_PRODUCT_VERSION);

std::wstring installedFolder()
{
    return registeredDirectory(processImage(GetCurrentProcess()), currentVersion.toStdWString());
}

ErrorInfo rejected(const char* code)
{
    auto error = makeError(ErrorCode::ConfigIo, "Could not prepare the verified platform update.");
    error.phase = code;
    return error;
}

bool validVersion(const QString& proposed)
{
    static QRegularExpression numeric(QStringLiteral("\\A(?:0|[1-9][0-9]*)(?:\\.(?:0|[1-9][0-9]*)){2}\\z"));
    int end = 0;
    const auto parsed = QVersionNumber::fromString(proposed, &end);
    return end == proposed.size() && numeric.match(proposed).hasMatch() &&
        QVersionNumber::compare(parsed, QVersionNumber::fromString(currentVersion)) > 0;
}
}

bool managedPlatformUpdateAvailable()
{
    const auto install = installedFolder();
    if (install.empty()) return false;
    const Handle updater(lockFile(install + L"\\" + helperFile));
    return updater && regularFile(updater.get(), maxSetupSize);
}

PlatformUpdateHandoff::PlatformUpdateHandoff(const QString& folder, QString version, QString digest)
    : staging_(QDir(folder).filePath(QString::fromWCharArray(distribution::handoffDirectoryPrefix) + QStringLiteral("XXXXXX"))),
      version_(std::move(version)), digest_(std::move(digest)) {}

Result<std::unique_ptr<PlatformUpdateHandoff>> PlatformUpdateHandoff::stage(const PlatformUpdateSetup& setup)
{
    using Output = Result<std::unique_ptr<PlatformUpdateHandoff>>;
    const auto install = installedFolder();
    static QRegularExpression digestPattern(QStringLiteral("\\A[0-9a-fA-F]{64}\\z"));
    if (install.empty() || !validVersion(setup.version) || !digestPattern.match(setup.sha256).hasMatch())
        return Output::failure(rejected("PLATFORM_UPDATE_INVALID"));

    const auto appData = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const auto updates = QDir(appData).filePath(QStringLiteral("updates"));
    if (appData.isEmpty() || !QDir().mkpath(updates)) return Output::failure(rejected("PLATFORM_UPDATE_STAGE_FAILED"));
    auto staged = std::unique_ptr<PlatformUpdateHandoff>(new PlatformUpdateHandoff(updates, setup.version, setup.sha256.toLower()));
    const auto updaterPath = install + L"\\" + helperFile;
    const Handle updater(lockFile(updaterPath)), original(lockFile(QDir::toNativeSeparators(setup.installerPath).toStdWString()));
    if (!staged->staging_.isValid() || !updater || !regularFile(updater.get(), maxSetupSize) ||
        !original || !regularFile(original.get(), maxSetupSize))
        return Output::failure(rejected("PLATFORM_UPDATE_STAGE_FAILED"));

    const auto setupCopy = staged->staging_.filePath(QString::fromWCharArray(setupFile));
    if (!QFile::copy(QString::fromStdWString(updaterPath), staged->staging_.filePath(QString::fromWCharArray(helperFile))) ||
        !QFile::copy(setup.installerPath, setupCopy))
        return Output::failure(rejected("PLATFORM_UPDATE_STAGE_FAILED"));
    const Handle copied(lockFile(QDir::toNativeSeparators(setupCopy).toStdWString()));
    if (!copied || sha256(copied.get()) != staged->digest_.toStdWString())
        return Output::failure(rejected("PLATFORM_UPDATE_DIGEST_MISMATCH"));
    return Output::success(std::move(staged));
}

Result<void> PlatformUpdateHandoff::launch(const QString& workspace, const QString& manifest, bool safeDesktop)
{
    HANDLE process = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &process,
                         SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, TRUE, 0))
        return Result<void>::failure(rejected("PLATFORM_UPDATE_HANDOFF_FAILED"));
    const Handle parent(process);
    SECURITY_ATTRIBUTES inheritance{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    const Handle admitted(CreateEventW(&inheritance, TRUE, FALSE, nullptr));
    if (!admitted) return Result<void>::failure(rejected("PLATFORM_UPDATE_HANDOFF_FAILED"));
    const auto dir = QDir::toNativeSeparators(staging_.path()).toStdWString();
    const auto helper = dir + L"\\" + helperFile;
    const Handle installed(lockFile(installedFolder() + L"\\" + helperFile)), staged(lockFile(helper));
    const auto digest = installed ? sha256(installed.get()) : std::wstring{};
    if (digest.empty() || !staged || sha256(staged.get()) != digest)
        return Result<void>::failure(rejected("PLATFORM_UPDATE_HANDOFF_FAILED"));
    std::vector<std::wstring> arguments{
        handleText(parent.get()), handleText(admitted.get()), currentVersion.toStdWString(), version_.toStdWString(),
        digest_.toStdWString(), workspace.toStdWString(), manifest.toStdWString(), safeDesktop ? L"safe" : L"default"};
    static constexpr std::array<const char*, updatePromptCount> promptIds{
        "startup.updateCloseFailed", "startup.updateBusy", "startup.updateInstallationChanged",
        "startup.updateRestartRequired", "startup.updateInstallFailed", "startup.updateStartFailed"};
    for (const auto* id : promptIds) {
        const auto text = startupText(id).left(static_cast<int>(maxUpdatePromptLength));
        if (text.isEmpty() || text.contains(QChar::Null))
            return Result<void>::failure(rejected("PLATFORM_UPDATE_HANDOFF_FAILED"));
        arguments.push_back(text.toStdWString());
    }
    const auto title = QGuiApplication::applicationDisplayName()
        .left(static_cast<int>(maxUpdatePromptLength)).replace(QChar::Null, QLatin1Char(' ')).trimmed();
    arguments.push_back(title.isEmpty() ? L"Workbench" : title.toStdWString());
    const Handle child(win_update::launch(helper, arguments, dir, {parent.get(), admitted.get()}));
    if (!child) return Result<void>::failure(rejected("PLATFORM_UPDATE_HANDOFF_FAILED"));
    HANDLE waiting[]{admitted.get(), child.get()};
    if (WaitForMultipleObjects(2, waiting, FALSE, 5000) != WAIT_OBJECT_0)
        return Result<void>::failure(rejected("PLATFORM_UPDATE_HANDOFF_FAILED"));
    staging_.setAutoRemove(false);
    return Result<void>::success();
}

UpdatedWorkspace::UpdatedWorkspace(const QString& ready, const QString& failed, const QString& recovery, const QString& version)
    : ready_(parseHandle(ready.toStdWString())), failed_(parseHandle(failed.toStdWString())),
      recovery_(parseHandle(recovery.toStdWString()))
{
    DWORD unused = 0;
    if (!ready_ || !failed_ || ready_ == failed_ ||
        !GetHandleInformation(ready_, &unused) || !GetHandleInformation(failed_, &unused)) {
        ready_ = failed_ = recovery_ = nullptr;
    } else {
        SetHandleInformation(ready_, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(failed_, HANDLE_FLAG_INHERIT, 0);
        if (recovery_ == ready_ || recovery_ == failed_ || !GetHandleInformation(recovery_, &unused))
            recovery_ = nullptr;
        if (recovery_) SetHandleInformation(recovery_, HANDLE_FLAG_INHERIT, 0);
        if (version != currentVersion || installedFolder().empty()) notifyFailure();
    }
}

UpdatedWorkspace::~UpdatedWorkspace()
{
    if (!active()) return;
    notifyFailure();
    CloseHandle(ready_);
    CloseHandle(failed_);
    if (recovery_) CloseHandle(recovery_);
}

bool UpdatedWorkspace::signal(void* event)
{
    if (!active() || settled_ || !event || !SetEvent(event)) return false;
    settled_ = true;
    return true;
}

bool UpdatedWorkspace::notifyReady() { return signal(ready_); }

void UpdatedWorkspace::notifyFailure() { (void)signal(failed_); }

void UpdatedWorkspace::notifyRecovery()
{
    if (!signal(recovery_)) notifyFailure();
}
}
