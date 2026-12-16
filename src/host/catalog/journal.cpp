/** @file journal.cpp
 * @brief 安装发布以索引原子替换为决策点。新索引只在工作区保存完成后写入。
 */
#include "journal.hpp"
#include <plugin_runtime/loader/qt_file.hpp>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

namespace plugin_runtime::extensions::detail {
namespace {
constexpr int maxJournalBytes = 12 * 1024 * 1024;
const QString journalName = QStringLiteral("catalog.pending.json");
/** @brief 标记为目录恢复故障，不在报告中泄漏原始工作区文本。 */
ErrorInfo fault(const char* reason, ErrorCode code = ErrorCode::ConfigConflict)
{
    auto error = makeError(code, reason);
    error.phase = "extensions.catalog.recovery";
    return error;
}
/** @brief 只接受普通文件，缺失的安装索引是首次安装时的合法基线。 */
Result<QByteArray> read(const QString& path, int limit)
{
    using Output = Result<QByteArray>;
    const QFileInfo info(path);
    if (info.isSymLink() || info.isJunction() || !info.isFile())
        return Output::failure(fault("Expected a regular catalog file."));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return Output::failure(fault("Cannot read the catalog file.", ErrorCode::ConfigIo));
    auto bytes = file.read(limit + 1);
    if (file.error() != QFileDevice::NoError || bytes.size() > limit)
        return Output::failure(fault("Could not read a bounded catalog file.", ErrorCode::ConfigIo));
    return Output::success(std::move(bytes));
}
/** @brief 计算当前选择的精确身份，缺失与空文件分开处理。 */
Result<QString> indexDigest(const QDir& root)
{
    const auto file = root.filePath("extensions.json");
    if (!QFileInfo::exists(file) && !QFileInfo(file).isSymLink()) return Result<QString>::success({});
    auto bytes = read(file, maxIndexBytes);
    return bytes.hasValue() ? Result<QString>::success(sha256(bytes.value())) : Result<QString>::failure(bytes.error());
}
/** @brief 只删除当前事务且未被替换的日志。 */
Result<void> erase(const QDir& root, const QString& hash)
{
    const auto path = root.filePath(journalName);
    const auto bytes = read(path, maxJournalBytes);
    if (!bytes.hasValue() || sha256(bytes.value()) != hash)
        return Result<void>::failure(fault("The pending installation record changed."));
    if (!QFile::remove(path))
        return Result<void>::failure(fault("Cannot finish the installation record.", ErrorCode::ConfigIo));
    return Result<void>::success();
}
/** @brief 只承认本事务预先登记的回滚内容，不将其他外部写入当作已恢复的配置。 */
bool rolledBack(const QJsonObject& state, const QString& digest)
{
    return state.contains("rollback") && state.value("rollback").toString() == digest;
}
/** @brief 索引提交后只接受目标配置。未提交时保留完整回滚，其他未知内容拒绝覆盖。 */
Result<void> reconcile(const QJsonObject& state, const QString& workspace, bool published)
{
    using Output = Result<void>;
    if (workspace.isEmpty()) return Output::failure(fault("The originating workspace is required."));
    auto observed = loader::readConfigurationFile(workspace);
    if (!observed.hasValue()) return Output::failure(observed.error());
    const auto& disk = observed.value().version;
    if (sha256(QByteArray::fromStdString(disk.path)) != state.value("workspace").toString())
        return Output::failure(fault("Open the workspace that initiated the pending installation."));
    const auto current = QString::fromStdString(disk.sha256);
    const auto expected = state.value("target").toString();
    const auto before = state.value("original").toString();
    const auto encoded = state.value("backup").toString().toLatin1();
    const auto bytes = QByteArray::fromBase64(encoded);
    if (bytes.toBase64() != encoded || bytes.size() > static_cast<int>(loader::ConfigurationFileLimits{}.maximumBytes)
        || (before.isEmpty() ? !bytes.isEmpty() : before != sha256(bytes)))
        return Output::failure(fault("Invalid configuration backup."));
    if (current == (published ? expected : before)) return Output::success();
    if (!published && current != expected && rolledBack(state, current)) return Output::success();
    if (!published && before.isEmpty() && observed.value().text == loader::emptyWorkspaceYaml)
        return Output::success();
    if (published || current != expected)
        return Output::failure(fault("The workspace changed outside the installation."));
    // 首次安装前没有配置文件。仅将确实由本事务写入的目标恢复为空工作区，不删除文件。
    auto backup = before.isEmpty() ? QByteArray(loader::emptyWorkspaceYaml) : bytes;
    const loader::ConfigurationFileSnapshot original{{disk.path, true, sha256(backup).toStdString()}, backup.toStdString()};
    auto written = loader::restoreConfigurationFile(disk, original);
    if (!written.hasValue()) return Output::failure(written.error());
    if (written.value().error) return Output::failure(*written.value().error);
    return Output::success();
}
}
QString sha256(const QByteArray& bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}
Result<QString> writableIndex(const QDir& root)
{
    const QFileInfo pending(root.filePath(journalName));
    if (pending.exists() || pending.isSymLink())
        return Result<QString>::failure(fault("Resolve the pending installation before changing the catalog."));
    return indexDigest(root);
}
Result<void> recoverPublication(const QDir& root, const QString& workspace)
{
    using Output = Result<void>;
    const auto path = root.filePath(journalName);
    if (!QFileInfo::exists(path) && !QFileInfo(path).isSymLink()) return Output::success();
    const auto bytes = read(path, maxJournalBytes);
    if (!bytes.hasValue()) return Output::failure(bytes.error());
    auto current = indexDigest(root);
    if (!current.hasValue()) return Output::failure(current.error());
    const auto record = QJsonDocument::fromJson(bytes.value()).object();
    const auto before = record.value("before").toString(), after = record.value("after").toString();
    static const QRegularExpression hash(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    if (record.value("formatVersion") != QJsonValue(1) || !record.value("before").isString() ||
        !(before.isEmpty() || hash.match(before).hasMatch()) || !hash.match(after).hasMatch() || after == before ||
        (current.value() != before && current.value() != after))
        return Output::failure(fault("The installation index conflicts with its pending record."));
    if (record.contains("workspace")) {
        const bool hasRollback = record.contains("rollback");
        if (record.size() != (hasRollback ? 8 : 7) || !hash.match(record.value("target").toString()).hasMatch() ||
            (hasRollback && !hash.match(record.value("rollback").toString()).hasMatch()) ||
            !record.value("original").isString() || !record.value("backup").isString())
            return Output::failure(fault("Incomplete pending workspace record."));
        const auto fixed = reconcile(record, workspace, current.value() == after);
        if (!fixed.hasValue()) return fixed;
    } else if (record.size() != 3) return Output::failure(fault("Unexpected installation record."));
    return erase(root, sha256(bytes.value()));
}
Result<void> Publication::store(QJsonObject state)
{
    const auto bytes = QJsonDocument(state).toJson(QJsonDocument::Compact);
    QSaveFile file(root_.filePath(journalName));
    file.setDirectWriteFallback(false);
    if (bytes.size() > maxJournalBytes || !file.open(QIODevice::WriteOnly) ||
        !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) ||
        file.write(bytes) != bytes.size() || !file.commit())
        return Result<void>::failure(fault("Cannot publish the installation recovery record.", ErrorCode::ConfigIo));
    state_ = std::move(state);
    journalHash_ = sha256(bytes);
    return Result<void>::success();
}
Result<void> Publication::begin(const QDir& root, const QString& before, const QString& after)
{
    const auto current = writableIndex(root);
    if (!current.hasValue()) return Result<void>::failure(current.error());
    if (current.value() != before || before == after)
        return Result<void>::failure(fault("The installation baseline changed."));
    root_ = root;
    return store({{"formatVersion", 1}, {"before", before}, {"after", after}});
}
Result<void> Publication::check(const QString& indexHash) const
{
    const auto journal = read(root_.filePath(journalName), maxJournalBytes);
    const auto current = indexDigest(root_);
    if (!journal.hasValue() || sha256(journal.value()) != journalHash_ || !current.hasValue() ||
        current.value() != indexHash)
        return Result<void>::failure(fault("The installation record or the selected package changed."));
    return Result<void>::success();
}
Result<void> Publication::bind(const QString& workspace, const std::string& target, const std::string& rollback)
{
    const auto ready = check(state_.value("before").toString());
    if (!ready.hasValue()) return ready;
    const auto limit = loader::ConfigurationFileLimits{}.maximumBytes;
    if (workspace.isEmpty() || !workspace_.isEmpty() || target.empty() || target.size() > limit || rollback.size() > limit)
        return Result<void>::failure(fault("Invalid or already bound workspace."));
    auto snapshot = loader::readConfigurationFile(workspace);
    if (!snapshot.hasValue()) return Result<void>::failure(snapshot.error());
    auto record = state_;
    record.insert("workspace", sha256(QByteArray::fromStdString(snapshot.value().version.path)));
    record.insert("original", QString::fromStdString(snapshot.value().version.sha256));
    record.insert("target", sha256(QByteArray::fromStdString(target)));
    if (!rollback.empty()) record.insert("rollback", sha256(QByteArray::fromStdString(rollback)));
    record.insert("backup", QString::fromLatin1(QByteArray::fromStdString(snapshot.value().text).toBase64()));
    auto result = store(record);
    if (result.hasValue()) workspace_ = workspace;
    return result;
}
Result<void> Publication::verify() const
{
    auto ready = check(state_.value("before").toString());
    if (!ready.hasValue() || workspace_.isEmpty()) return ready;
    return reconcile(state_, workspace_, true);
}
Result<void> Publication::abort() const
{
    auto ready = check(state_.value("before").toString());
    if (!ready.hasValue()) return ready;
    if (!workspace_.isEmpty()) {
        auto disk = loader::readConfigurationFile(workspace_);
        if (!disk.hasValue()) return Result<void>::failure(disk.error());
        const auto current = QString::fromStdString(disk.value().version.sha256);
        if (current != state_.value("original").toString() && !rolledBack(state_, current))
            return Result<void>::failure(fault("Workspace restoration is required before discarding this operation."));
    }
    return erase(root_, journalHash_);
}
Result<void> Publication::finish() const
{
    const auto ready = check(state_.value("after").toString());
    return ready.hasValue() ? erase(root_, journalHash_) : ready;
}
}
