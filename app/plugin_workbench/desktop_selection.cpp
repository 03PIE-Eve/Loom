#include "desktop_selection.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>

namespace plugin_runtime::workbench {
namespace {
bool validId(const QString& id)
{
    static const QRegularExpression pattern(QStringLiteral("\\A[A-Za-z][A-Za-z0-9_-]*(\\.[A-Za-z0-9_-]+)*\\z"));
    return id.size() <= 128 && pattern.match(id).hasMatch();
}
Result<DesktopPreference> readPreference(const QString& directory, const QString& defaultModule)
{
    using Output = Result<DesktopPreference>;
    QFile file(QDir(directory).filePath("desktop-selection.json"));
    if (!file.exists()) return Output::success({defaultModule, false});
    if (!file.open(QIODevice::ReadOnly) || file.size() > 4096)
        return Output::failure(makeError(ErrorCode::ConfigIo, "Cannot read desktop selection."));
    auto obj = QJsonDocument::fromJson(file.readAll()).object();
    if (obj.value("version").toInt() != 1 || !validId(obj.value("moduleId").toString()) ||
        !obj.value("starting").isBool())
        return Output::failure(makeError(ErrorCode::ConfigInvalid, "Invalid desktop selection."));
    return Output::success({obj.value("moduleId").toString(), obj.value("starting").toBool()});
}
Result<void> writePreference(const QString& directory, const DesktopPreference& state)
{
    QSaveFile file(QDir(directory).filePath("desktop-selection.json"));
    auto bytes = QJsonDocument(QJsonObject{{"version", 1}, {"moduleId", state.module},
        {"starting", state.starting}}).toJson(QJsonDocument::Compact);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return Result<void>::failure(makeError(ErrorCode::ConfigIo, "Cannot persist desktop selection."));
    return Result<void>::success();
}
std::unique_ptr<QLockFile> lock(const QString& directory, const char* file)
{
    auto guard = std::make_unique<QLockFile>(QDir(directory).filePath(QString::fromLatin1(file)));
    guard->setStaleLockTime(0); // A live slow launch must never be mistaken for a crashed owner.
    guard->tryLock(0);
    return guard;
}
ErrorInfo busy()
{
    return makeError(ErrorCode::ConfigConflict, "Desktop selection is busy or its lock cannot be created.");
}
}
DesktopSelection::DesktopSelection(QString directory, QString defaultModule)
    : directory_(std::move(directory)), defaultModule_(std::move(defaultModule)), selected_(defaultModule_) {}
DesktopSelection::~DesktopSelection() = default;

void DesktopSelection::useDefaultModule(QString module)
{
    defaultModule_ = std::move(module);
    selected_ = defaultModule_;
}

Result<QString> DesktopSelection::requested() const
{
    const auto value = preference();
    return value.hasValue() ? Result<QString>::success(value.value().module)
                            : Result<QString>::failure(value.error());
}

Result<DesktopPreference> DesktopSelection::preference() const
{
    return readPreference(directory_, defaultModule_);
}

Result<void> DesktopSelection::request(QString id)
{
    if (!validId(id)) return Result<void>::failure(makeError(ErrorCode::InvalidArgument, "Invalid desktop module id."));
    if (!QDir().mkpath(directory_)) return Result<void>::failure(makeError(ErrorCode::ConfigIo, "Cannot create desktop settings directory."));
    auto guard = lock(directory_, "desktop-selection.lock");
    if (!guard->isLocked()) return Result<void>::failure(busy());
    auto trial = lock(directory_, "desktop-startup.lock");
    if (!trial->isLocked()) return Result<void>::failure(busy());
    return writePreference(directory_, {std::move(id), false});
}

Result<QString> DesktopSelection::begin(bool safe)
{
    using Out = Result<QString>;
    if (trial_) return Out::failure(busy());
    selected_ = defaultModule_;
    if (safe || !QFileInfo::exists(QDir(directory_).filePath("desktop-selection.json")))
        return Out::success(selected_);
    auto guard = lock(directory_, "desktop-selection.lock");
    if (!guard->isLocked()) return Out::success(selected_);
    auto read = preference();
    if (!read.hasValue()) {
        // A corrupt preference must not lock its user out of the extension manager.
        return Out::success(selected_);
    }
    auto state = read.value();
    if (state.module == selected_) return Out::success(selected_);
    auto trial = lock(directory_, "desktop-startup.lock");
    if (!trial->isLocked()) return Out::success(selected_);
    if (state.starting) {
        // The owner of the previous attempt exited before acknowledging its visible window.
        auto reset = writePreference(directory_, {defaultModule_, false});
        return reset.hasValue() ? Out::success(selected_) : Out::failure(reset.error());
    }
    state.starting = true;
    auto saved = writePreference(directory_, state);
    if (!saved.hasValue()) return Out::failure(saved.error());
    selected_ = state.module;
    trial_ = std::move(trial);
    return Out::success(selected_);
}
Result<void> DesktopSelection::finish(bool succeeded)
{
    if (!trial_) return Result<void>::success();
    // While trial_ is held, competing readers choose the default desktop and writers cannot mutate the preference.
    auto saved = writePreference(directory_, {succeeded ? selected_ : defaultModule_, false});
    if (saved.hasValue()) trial_.reset();
    return saved;
}
Result<void> DesktopSelection::confirm() { return finish(true); }
Result<void> DesktopSelection::recover()
{
    auto reset = finish(false);
    if (reset.hasValue()) selected_ = defaultModule_;
    return reset;
}
Result<void> DesktopSelection::defer() { return finish(true); }

}
