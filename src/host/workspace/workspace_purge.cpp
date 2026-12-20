/** @file workspace_purge.cpp
 * @brief 宿主工作区的进程租约、受管配置登记与离线清理回滚。
 */
#include "desktop_text.hpp"
#include <plugin_runtime/host/workspace_purge.hpp>
#include <QStandardPaths>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUuid>

namespace plugin_runtime::workbench {
namespace {
constexpr auto pathRegistry = "workspaces.json";
constexpr qint64 maxRegistryBytes = 1024 * 1024;

/** @brief 将租约或清理失败包装为可显示的配置错误。 */
ErrorInfo registryError(const char* message)
{
    return makeError(ErrorCode::ConfigIo, workspaceText(message).toStdString());
}

/** @brief 按平台的大小写规则比较已规范化的路径。 */
bool samePath(const QString& first, const QString& second)
{
#ifdef Q_OS_WIN
    return first.compare(second, Qt::CaseInsensitive) == 0;
#else
    return first == second;
#endif
}

/** @brief 收集活动和禁用实例的配置，拒绝别名冲突。 */
Result<std::string> collectReferences(const loader::ParsedConfiguration& source, const extensions::Package& package,
                                      QStringList& configs)
{
    std::string alias;
    for (const auto& entry : source.structure().entries()) {
        const auto& row = entry.second;
        if (row.plugin != package.pluginId.toStdString() || row.module == "builtin") continue;
        const auto module = source.structure().modules().find(row.module);
        if (module == source.structure().modules().end() || module->second != "module.json") continue;
        if ((row.module != "extension" && row.module != package.moduleId.toStdString()) ||
            (!alias.empty() && alias != row.module))
            return Result<std::string>::failure(registryError("extensions.workspaceReferenceBelongsToADifferentModule"));
        alias = row.module;
        configs.push_back(QString::fromStdString(row.config));
    }
    return Result<std::string>::success(std::move(alias));
}

/** @brief 基于预览时的版本提交，并记录本次写入版本。 */
Result<loader::ConfigurationFileVersion> write(const QString& path, const loader::ParsedConfiguration& source,
                                              const loader::ConfigurationFileVersion& baseline)
{
    using Output = Result<loader::ConfigurationFileVersion>;
    const auto result = loader::commitParsedConfigurationFile(path, source, baseline);
    if (!result.hasValue()) return Output::failure(result.error());
    if (result.value().outcome == loader::FileCommitOutcome::Conflict)
        return Output::failure(result.value().error.value_or(registryError("extensions.workspaceChangesCouldNotBeSaved")));
    return Output::success(result.value().disk.version);
}
}

WorkspacePurgeRegistry::WorkspacePurgeRegistry(QString root) : root_(std::move(root)) {}

Result<std::unique_ptr<QLockFile>> WorkspacePurgeRegistry::lock() const
{
    using Output = Result<std::unique_ptr<QLockFile>>;
    if (!root_.isAbsolute() || !root_.mkpath("leases"))
        return Output::failure(registryError("extensions.cannotTrackWorkspaceData"));
    auto gate = std::make_unique<QLockFile>(root_.filePath("registry.lock"));
    gate->setStaleLockTime(0);
    if (!gate->tryLock(1000)) return Output::failure(registryError("extensions.pluginDataRemovalInProgress"));
    return Output::success(std::move(gate));
}

Result<void> WorkspacePurgeRegistry::enter()
{
    if (active()) return Result<void>::success();
    const auto gate = lock();
    if (!gate.hasValue()) return Result<void>::failure(gate.error());
    leasePath_ = root_.filePath("leases/" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".lock");
    auto lease = std::make_unique<QLockFile>(leasePath_);
    lease->setStaleLockTime(0);
    if (!lease->tryLock(0)) return Result<void>::failure(registryError("extensions.cannotTrackWorkspaceData"));
    lease_ = std::move(lease);
    return Result<void>::success();
}

Result<QStringList> WorkspacePurgeRegistry::paths() const
{
    using Output = Result<QStringList>;
    QFile input(root_.filePath(pathRegistry));
    if (!QFileInfo::exists(input.fileName())) return Output::success({});
    if (!input.open(QIODevice::ReadOnly) || input.size() > maxRegistryBytes)
        return Output::failure(registryError("extensions.cannotTrackWorkspaceData"));
    const auto document = QJsonDocument::fromJson(input.read(maxRegistryBytes + 1));
    if (!document.isArray()) return Output::failure(registryError("extensions.cannotTrackWorkspaceData"));
    QStringList result;
    for (const auto row : document.array()) {
        const auto path = row.toString();
        if (!QDir::isAbsolutePath(path) || path.contains(QChar(0)))
            return Output::failure(registryError("extensions.cannotTrackWorkspaceData"));
        result.append(path);
    }
    return Output::success(std::move(result));
}

Result<void> WorkspacePurgeRegistry::remember(const QString& path)
{
    if (!lease_ || !QDir::isAbsolutePath(path))
        return Result<void>::failure(registryError("extensions.cannotTrackWorkspaceData"));
    const auto gate = lock();
    if (!gate.hasValue()) return Result<void>::failure(gate.error());
    auto known = paths();
    if (!known.hasValue()) return Result<void>::failure(known.error());
    for (const auto& existing : known.value())
        if (samePath(existing, path)) return Result<void>::success();
    known.value().append(path);
    const auto bytes = QJsonDocument(QJsonArray::fromStringList(known.value())).toJson(QJsonDocument::Compact);
    QSaveFile output(root_.filePath(pathRegistry));
    if (bytes.size() > maxRegistryBytes || !output.open(QIODevice::WriteOnly) ||
        output.write(bytes) != bytes.size() || !output.commit())
        return Result<void>::failure(registryError("extensions.cannotTrackWorkspaceData"));
    return Result<void>::success();
}

Result<void> WorkspacePurgeRegistry::track(const QString& path)
{
    auto current = remember(path);
    if (!current.hasValue()) return current;
    const QDir appData(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    const auto previous = appData.filePath("platform-workspace/session.yaml");
    if (!QFileInfo::exists(previous) || samePath(path, previous)) return Result<void>::success();
    const auto disk = loader::readConfigurationFile(previous);
    if (!disk.hasValue()) return Result<void>::failure(disk.error());
    return remember(QString::fromStdString(disk.value().version.path));
}

Result<WorkspacePurgeRegistry::Scope> WorkspacePurgeRegistry::scan(
    const loader::ConfigurationFileVersion& currentBaseline, const Visit& visit) const
{
    using Output = Result<Scope>;
    Scope result;
    if (!lease_) return Output::failure(registryError("extensions.cannotTrackWorkspaceData"));
    auto gate = lock();
    if (!gate.hasValue()) return Output::failure(gate.error());
    const QDir leases(root_.filePath("leases"));
    for (const auto& name : leases.entryList({"*.lock"}, QDir::Files | QDir::Hidden)) {
        const auto path = leases.filePath(name);
        if (samePath(path, leasePath_)) continue;
        QLockFile other(path);
        other.setStaleLockTime(0);
        if (!other.tryLock(0)) {
            // 列举与探测之间，对方可能已退出并删除了租约。
            if (!QFileInfo::exists(path)) continue;
            result.exclusive = false;
        }
    }
    auto known = paths();
    if (!known.hasValue()) return Output::failure(known.error());
    result.gate = std::move(gate).value();
    bool registered = false;
    loader::YamlLimits limits;
    limits.maximumInputBytes = loader::ConfigurationFileLimits{}.maximumBytes;
    for (const auto& path : known.value()) {
        const auto disk = loader::readConfigurationFile(path);
        if (!disk.hasValue()) return Output::failure(disk.error());
        if (!samePath(path, QString::fromStdString(disk.value().version.path)))
            return Output::failure(registryError("extensions.workspaceLocationChangedBeforeRemoval"));
        const bool active = samePath(path, QString::fromStdString(currentBaseline.path));
        if (active && (disk.value().version.exists != currentBaseline.exists ||
                       disk.value().version.sha256 != currentBaseline.sha256))
            return Output::failure(registryError("extensions.workspaceChangesCouldNotBeSaved"));
        if (active) registered = true;
        else result.versions.insert(path, QString::fromStdString(disk.value().version.sha256));
        if (!disk.value().version.exists) continue;
        auto source = loader::parseConfiguration(disk.value().text, limits);
        if (!source.hasValue()) return Output::failure(source.error());
        if (!active) {
            for (const auto& row : source.value().structure().entries()) {
                result.otherPlugins.insert(QString::fromStdString(row.second.plugin));
                result.otherModules.insert(QString::fromStdString(row.second.module));
            }
        }
        if (visit) {
            const auto visited = visit(path, disk.value(), source.value(), active);
            if (!visited.hasValue()) return Output::failure(visited.error());
        }
    }
    if (!registered && !visit) return Output::failure(registryError("extensions.cannotTrackWorkspaceData"));
    return Output::success(std::move(result));
}

Result<WorkspacePurgeRegistry::Scope> WorkspacePurgeRegistry::inspect(const loader::ConfigurationFileVersion& baseline) const
{
    return scan(baseline, {});
}

Result<void> WorkspacePurgeRegistry::Scope::verify(const loader::ConfigurationFileVersion& baseline) const
{
    if (!gate || !gate->isLocked()) return Result<void>::failure(registryError("extensions.cannotTrackWorkspaceData"));
    auto files = versions;
    files.insert(QString::fromStdString(baseline.path), QString::fromStdString(baseline.sha256));
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        const auto disk = loader::readConfigurationFile(it.key());
        if (!disk.hasValue()) return Result<void>::failure(disk.error());
        const auto& version = disk.value().version;
        if (!samePath(it.key(), QString::fromStdString(version.path)) ||
            it.value() != QString::fromStdString(version.sha256))
            return Result<void>::failure(registryError("extensions.workspaceChangesCouldNotBeSaved"));
    }
    return Result<void>::success();
}

Result<WorkspacePurgeRegistry::Purge> WorkspacePurgeRegistry::plan(const extensions::Package& package,
    const loader::ParsedConfiguration& current, const loader::ConfigurationFileVersion& currentBaseline) const
{
    using Output = Result<Purge>;
    Purge result;
    auto currentAlias = collectReferences(current, package, result.configurations);
    if (!currentAlias.hasValue()) return Output::failure(currentAlias.error());
    result.currentAlias = std::move(currentAlias).value();
    auto scope = scan(currentBaseline, [&](const auto& path, const auto& disk, const auto& source, bool active) {
        const auto alias = collectReferences(source, package, result.configurations);
        if (!alias.hasValue()) return Result<void>::failure(alias.error());
        if (active || alias.value().empty()) return Result<void>::success();
        loader::YamlLimits limits;
        limits.maximumInputBytes = loader::ConfigurationFileLimits{}.maximumBytes;
        auto next = loader::removeConfigurationEntries(source, package.pluginId.toStdString(), alias.value(), limits);
        if (!next.hasValue()) return Result<void>::failure(next.error());
        result.offline.push_back({path, disk, std::move(next).value(), {}});
        return Result<void>::success();
    });
    if (!scope.hasValue()) return Output::failure(scope.error());
    if (!scope.value().exclusive) return Output::failure(registryError("extensions.closeOtherWorkbenchesToDeleteData"));
    result.gate = std::move(scope.value().gate);
    result.configurations.removeDuplicates();
    return Output::success(std::move(result));
}

Result<void> WorkspacePurgeRegistry::Purge::applyOffline()
{
    for (auto& edit : offline) {
        auto changed = write(edit.path, edit.after, edit.before.version);
        if (!changed.hasValue()) return Result<void>::failure(changed.error());
        edit.written = std::move(changed).value();
    }
    return Result<void>::success();
}

Result<void> WorkspacePurgeRegistry::Purge::restoreOffline()
{
    std::optional<ErrorInfo> error;
    for (auto& edit : offline) {
        if (!edit.written) continue;
        const auto restored = loader::restoreConfigurationFile(*edit.written, edit.before);
        if (!restored.hasValue()) error = restored.error();
        else if (restored.value().outcome == loader::FileCommitOutcome::Conflict)
            error = restored.value().error.value_or(registryError("extensions.workspaceChangesCouldNotBeSaved"));
        else edit.written.reset();
    }
    return error ? Result<void>::failure(*error) : Result<void>::success();
}
}
