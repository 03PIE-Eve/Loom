#include "bundle_overlays.hpp"
#include "package_p.hpp"
#include "workspace_extension_contract.hpp"
#include "native_file_p.hpp"
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QUuid>
#include <QVersionNumber>
#include <algorithm>
#include <array>
#include <cstring>
#include <tuple>

namespace plugin_runtime::workbench {
namespace {
constexpr int maxJson = 32 * 1024;
constexpr std::uint64_t maxPackage = 270532608;

ErrorInfo invalidBundle()
{
    auto error = makeError(ErrorCode::ConfigInvalid, "Bundled plugin update did not match the configured release.");
    error.phase = "WORKBENCH_BUNDLE_UPDATE_INVALID";
    return error;
}

ErrorInfo storageFailure()
{
    auto error = makeError(ErrorCode::ConfigIo, "Could not lock or update the bundled plugin state.");
    error.phase = "WORKBENCH_BUNDLE_STATE_UNAVAILABLE";
    return error;
}

bool matchesDirectory(const module::detail::OpenedPath& opened, const QDir& directory)
{
    return opened.valid() && opened.finalPath().compare(directory.absolutePath(), Qt::CaseInsensitive) == 0;
}

QByteArray readJson(const QString& name)
{
    QFile file(name);
    if (!file.open(QIODevice::ReadOnly) || file.size() > maxJson) return {};
    auto bytes = file.read(maxJson + 1);
    return file.error() == QFileDevice::NoError && bytes.size() <= maxJson ? bytes : QByteArray{};
}

bool isDigest(const QString& digest)
{
    static const QRegularExpression hex(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    return hex.match(digest).hasMatch();
}

bool validPins(const QJsonObject& pins)
{
    return pins.size() <= static_cast<int>(std::tuple_size_v<ProductPlugins>) &&
        std::all_of(pins.constBegin(), pins.constEnd(), [](const auto& digest) { return isDigest(digest.toString()); });
}

std::unique_ptr<QLockFile> lockState(const QDir& root)
{
    auto lock = std::make_unique<QLockFile>(root.absoluteFilePath("state.lock"));
    lock->setStaleLockTime(0);
    return lock->tryLock(0) ? std::move(lock) : nullptr;
}

bool localDirectory(const QDir& directory)
{
    const module::detail::OpenedPath opened(directory.absolutePath(), true, false);
    return matchesDirectory(opened, directory);
}

// 只在重复暂存时比较两个目录。输入已通过解包校验，实际文件以禁止写入、禁止重定向的句柄读取。
bool matchesStagedFiles(const QDir& existing, const QDir& staged)
{
    const module::detail::OpenedPath folder(existing.absolutePath(), true, false);
    if (!matchesDirectory(folder, existing)) return false;
    constexpr auto entries = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System;
    const auto names = staged.entryList(entries, QDir::Name);
    const auto cachedNames = existing.entryList(entries, QDir::Name);
    if (!std::equal(names.cbegin(), names.cend(), cachedNames.cbegin(), cachedNames.cend())) return false;
    for (const auto& name : names) {
        const module::detail::OpenedPath cached(existing.filePath(name), false, false);
        const module::detail::OpenedPath fresh(staged.filePath(name), false, false);
        if (!cached.valid() || cached.links() != 1 || !fresh.valid() || cached.size() != fresh.size()) return false;
        std::array<char, 32768> left, right;
        for (auto remaining = fresh.size(); remaining > 0;) {
            const auto count = static_cast<DWORD>(std::min<std::uint64_t>(left.size(), remaining));
            DWORD a = 0, b = 0;
            if (!cached.read(left.data(), count, a) || !fresh.read(right.data(), count, b) ||
                a != count || b != count || std::memcmp(left.data(), right.data(), count) != 0) return false;
            remaining -= count;
        }
    }
    return true;
}

bool isNewer(const QString& next, const QString& current)
{
    int end = 0;
    const auto candidate = QVersionNumber::fromString(next, &end);
    if (end != next.size() || candidate.segmentCount() != 3) return false;
    const auto previous = QVersionNumber::fromString(current, &end);
    return end == current.size() && previous.segmentCount() == 3 && QVersionNumber::compare(candidate, previous) > 0;
}
}

BundleOverlays::BundleOverlays(const QString& data, const QString& installation, QString contract)
    : installation_(installation), contract_(std::move(contract))
{
    const auto identity = installation_.absolutePath().toCaseFolded().toUtf8() + '\n' +
        contract_.toUtf8() + '\n' + readJson(installation_.filePath("system/packages/profile.json"));
    const auto key = QString::fromLatin1(QCryptographicHash::hash(identity, QCryptographicHash::Sha256).toHex());
    root_ = QDir(QDir(data).absoluteFilePath(QStringLiteral("bundle-updates/") + key));
}

Result<ProductPlugins> BundleOverlays::configuredPlugins() const
{
    if (plugins_) return Result<ProductPlugins>::success(*plugins_);
    auto configured = readProductPlugins(QDir(installation_.filePath("system/packages")));
    return configured.hasValue() ? std::move(configured) : Result<ProductPlugins>::failure(invalidBundle());
}

Result<BundleOverlayState> BundleOverlays::state() const
{
    using Output = Result<BundleOverlayState>;
    const auto filename = root_.absoluteFilePath("state.json");
    if (!QFile::exists(filename)) return Output::success({});
    const module::detail::OpenedPath pinned(filename, false, false);
    if (!pinned.valid() || pinned.links() != 1 || pinned.size() > maxJson) return Output::failure(storageFailure());
    const auto object = QJsonDocument::fromJson(readJson(filename)).object();
    auto invalidState = storageFailure();
    invalidState.code = ErrorCode::ConfigInvalid;
    if (!object.value("confirmed").isObject() || !object.value("testing").isBool())
        return Output::failure(invalidState);
    BundleOverlayState result{object.value("confirmed").toObject(), {}, object.value("testing").toBool()};
    const auto version = object.value("formatVersion");
    if (version == QJsonValue(1) && object.size() == 5 &&
        object.value("pendingModule").isString() && object.value("pendingHash").isString()) {
        const auto module = object.value("pendingModule").toString();
        const auto hash = object.value("pendingHash").toString();
        if (module.isEmpty() != hash.isEmpty()) return Output::failure(invalidState);
        if (!module.isEmpty()) result.pending.insert(module, hash);
    } else if (version == QJsonValue(2) && object.size() == 4 && object.value("pending").isObject()) {
        result.pending = object.value("pending").toObject();
    } else {
        return Output::failure(invalidState);
    }
    if (!validPins(result.confirmed) || !validPins(result.pending) || (result.testing && result.pending.isEmpty()))
        return Output::failure(invalidState);
    return Output::success(std::move(result));
}

Result<void> BundleOverlays::save(const BundleOverlayState& value) const
{
    QSaveFile file(root_.absoluteFilePath("state.json"));
    const auto bytes = QJsonDocument(QJsonObject{{"formatVersion", 2}, {"confirmed", value.confirmed},
        {"pending", value.pending}, {"testing", value.testing}})
        .toJson(QJsonDocument::Compact);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return Result<void>::failure(storageFailure());
    return Result<void>::success();
}

bool BundleOverlays::compatible(const ProductPlugin& slot, const extensions::Package& package, const QString& digest) const
{
    return package.moduleId == slot.moduleId && package.pluginId == slot.pluginId && package.kind == slot.kind &&
        package.packageHash == digest && package.updateSource && *package.updateSource == slot.source &&
        package.workbenchContract == contract_;
}

QString BundleOverlays::candidateDirectory(const ProductPlugin& slot, const QString& digest) const
{
    return root_.absoluteFilePath(slot.role + '-' + digest);
}

Result<extensions::Package> BundleOverlays::inspect(const ProductPlugin& slot, const QString& digest, QJsonObject* english) const
{
    using Output = Result<extensions::Package>;
    if (!isDigest(digest)) return Output::failure(invalidBundle());
    const QDir stage(candidateDirectory(slot, digest));
    const module::detail::OpenedPath folder(stage.absolutePath(), true, false);
    if (!matchesDirectory(folder, stage)) return Output::failure(invalidBundle());
    const auto archive = stage.absoluteFilePath("package.pluginpkg");
    const module::detail::OpenedPath pinned(archive, false, false);
    if (!pinned.valid() || pinned.links() != 1 || pinned.size() > maxPackage) return Output::failure(invalidBundle());
    auto opened = extensions::detail::unpack(archive, {}, true, english);
    if (!opened.hasValue()) return opened;
    auto package = std::move(opened).value();
    if (!compatible(slot, package, digest) || (english && english->isEmpty()))
        return Output::failure(invalidBundle());
    package.manifestPath = stage.absoluteFilePath("module.json");
    return Output::success(std::move(package));
}

Result<void> BundleOverlays::stage(const BundledUpdateSetup& setup, const extensions::Package& current)
{
    using Output = Result<void>;
    if (trialLock_ || !isDigest(setup.sha256) || setup.installedHash != current.packageHash || setup.moduleId != current.moduleId ||
        setup.workbenchContract != contract_)
        return Output::failure(invalidBundle());
    const auto configured = configuredPlugins();
    if (!configured.hasValue()) return Output::failure(configured.error());
    const auto& all = configured.value();
    const auto slot = std::find_if(all.cbegin(), all.cend(), [&](const auto& entry) { return entry.moduleId == setup.moduleId; });
    if (slot == all.cend() || !(slot->source == setup.source) || (current.updateSource && *current.updateSource != slot->source))
        return Output::failure(invalidBundle());
    if (!QDir().mkpath(root_.absolutePath()) || !localDirectory(root_)) return Output::failure(storageFailure());
    const auto lock = lockState(root_);
    if (!lock) return Output::failure(storageFailure());
    auto snapshot = state();
    if (!snapshot.hasValue()) return Output::failure(snapshot.error());
    auto value = std::move(snapshot).value();
    const auto confirmed = value.confirmed.value(slot->moduleId).toString();
    const auto pending = value.pending.value(slot->moduleId).toString();
    if (value.testing || confirmed != (current.manifestPath.isEmpty() ? QString{} : current.packageHash) ||
        (!pending.isEmpty() && pending != setup.sha256))
        return Output::failure(makeError(ErrorCode::ConfigConflict,
            "The reviewed bundled version changed, the same plugin already has a candidate, or a trial is in progress."));
    const module::detail::OpenedPath original(setup.packagePath, false, false);
    if (!original.valid() || original.size() > maxPackage || original.size() == 0)
        return Output::failure(invalidBundle());
    QTemporaryDir temporary(root_.absoluteFilePath("pending-XXXXXX"));
    const auto copied = temporary.filePath("package.pluginpkg");
    if (!temporary.isValid() || !QFile::copy(setup.packagePath, copied)) return Output::failure(storageFailure());
    auto package = extensions::detail::unpack(copied, temporary.path(), true);
    if (!package.hasValue()) return Output::failure(package.error());
    if (!compatible(*slot, package.value(), setup.sha256) || package.value().workbenchVersion != setup.workbenchVersion ||
        !isNewer(package.value().version, current.version) ||
        !QFile::exists(temporary.filePath(slot->library))) return Output::failure(invalidBundle());
    const auto target = candidateDirectory(*slot, setup.sha256);
    const bool exists = QFile::exists(target);
    if (!exists || !matchesStagedFiles(QDir(target), QDir(temporary.path()))) {
        QString damaged;
        if (!pending.isEmpty()) {
            // 先撤回已损坏的同模块候选。即使修复被中断，启动也不会引用缺失的目录。
            value.pending.remove(slot->moduleId);
            const auto unpinned = save(value);
            if (!unpinned.hasValue()) return unpinned;
        }
        if (exists) {
            damaged = target + QStringLiteral(".damaged-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
            if (!localDirectory(QDir(target)) || !root_.rename(target, damaged)) return Output::failure(storageFailure());
        }
        if (!root_.rename(temporary.path(), target)) {
            if (!damaged.isEmpty()) root_.rename(damaged, target);
            return Output::failure(storageFailure());
        }
        temporary.setAutoRemove(false);
    }
    value.pending.insert(slot->moduleId, setup.sha256);
    return save(value);
}

Result<QVector<extensions::Package>> BundleOverlays::select(BundleLaunch requested)
{
    using Output = Result<QVector<extensions::Package>>;
    failedModule_.clear();
    messages_ = {};
    if (requested == BundleLaunch::Installer || !QFile::exists(root_.absoluteFilePath("state.json")))
        return Output::success({});
    selected_ = BundleLaunch::Confirmed;
    if (!localDirectory(root_)) return Output::failure(storageFailure());
    auto lock = lockState(root_);
    auto snapshot = state();
    if (!snapshot.hasValue()) return Output::failure(snapshot.error());
    auto value = std::move(snapshot).value();
    if (lock && value.testing) {
        value.testing = false;
        value.pending = {};
        const auto recovered = save(value);
        if (!recovered.hasValue()) return Output::failure(recovered.error());
    }
    inUse_ = value;
    if (lock && requested == BundleLaunch::Trial && !value.pending.isEmpty()) {
        value.testing = true;
        const auto started = save(value);
        if (!started.hasValue()) return Output::failure(started.error());
        trialLock_ = std::move(lock);
        selected_ = BundleLaunch::Trial;
    }
    auto pins = value.confirmed;
    if (selected_ == BundleLaunch::Trial)
        for (auto pin = value.pending.constBegin(); pin != value.pending.constEnd(); ++pin)
            pins.insert(pin.key(), pin.value());
    if (pins.isEmpty()) {
        selected_ = BundleLaunch::Installer;
        return Output::success({});
    }
    const auto configured = configuredPlugins();
    if (!configured.hasValue()) return Output::failure(configured.error());
    QVector<extensions::Package> selected;
    for (const auto& slot : configured.value()) {
        if (!pins.contains(slot.moduleId)) continue;
        QJsonObject english;
        auto package = inspect(slot, pins.value(slot.moduleId).toString(), &english);
        if (!package.hasValue()) {
            failedModule_ = slot.moduleId;
            return Output::failure(package.error());
        }
        messages_[slot.moduleId] = english;
        selected.push_back(std::move(package).value());
    }
    if (selected.size() != pins.size()) return Output::failure(invalidBundle());
    return Output::success(std::move(selected));
}

Result<void> BundleOverlays::confirm()
{
    if (!trialLock_) return Result<void>::success();
    auto value = inUse_;
    for (auto pin = value.pending.constBegin(); pin != value.pending.constEnd(); ++pin)
        value.confirmed.insert(pin.key(), pin.value());
    value.pending = {};
    value.testing = false;
    const auto saved = save(value);
    if (!saved.hasValue()) return saved;
    inUse_ = std::move(value);
    trialLock_.reset();
    selected_ = BundleLaunch::Confirmed;
    return Result<void>::success();
}

Result<void> BundleOverlays::defer()
{
    if (!trialLock_) return Result<void>::success();
    auto value = inUse_;
    value.testing = false;
    const auto saved = save(value);
    if (!saved.hasValue()) return saved;
    inUse_ = std::move(value);
    trialLock_.reset();
    selected_ = BundleLaunch::Confirmed;
    return Result<void>::success();
}

Result<bool> BundleOverlays::reject(const QString& failedModule)
{
    using Output = Result<bool>;
    if (selected_ == BundleLaunch::Installer) return Output::success(false);
    if (trialLock_) {
        auto value = inUse_;
        bool unpinned = false;
        if (failedModule.isEmpty()) {
            value.pending = {};
        } else if (value.pending.contains(failedModule)) {
            value.pending.remove(failedModule);
            unpinned = true;
        } else {
            unpinned = value.confirmed.contains(failedModule);
            value.confirmed.remove(failedModule);
        }
        value.testing = false;
        const auto saved = save(value);
        if (!saved.hasValue()) return Output::failure(saved.error());
        inUse_ = std::move(value);
        trialLock_.reset();
        selected_ = BundleLaunch::Confirmed;
        return Output::success(unpinned && !inUse_.pending.isEmpty());
    }
    if (!localDirectory(root_)) return Output::failure(storageFailure());
    auto lock = lockState(root_);
    if (!lock) return Output::failure(storageFailure());
    auto snapshot = state();
    if (!snapshot.hasValue()) {
        if (snapshot.error().code != ErrorCode::ConfigInvalid) return Output::failure(snapshot.error());
        const auto saved = save({});
        return saved.hasValue() ? Output::success(false) : Output::failure(saved.error());
    }
    auto value = std::move(snapshot).value();
    if (value.testing) return Output::success(false);
    if (failedModule.isEmpty()) {
        if (value.confirmed != inUse_.confirmed) return Output::success(false);
        const auto saved = save({});
        return saved.hasValue() ? Output::success(false) : Output::failure(saved.error());
    }
    const auto pin = inUse_.confirmed.value(failedModule);
    if (pin.isUndefined() || pin != value.confirmed.value(failedModule)) return Output::success(false);
    value.confirmed.remove(failedModule);
    const auto saved = save(value);
    return saved.hasValue() ? Output::success(!value.pending.isEmpty()) : Output::failure(saved.error());
}
}
