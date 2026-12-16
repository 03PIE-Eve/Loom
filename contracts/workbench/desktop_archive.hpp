/** @file desktop_archive.hpp
 * @brief 桌面与日志服务共享的归档事件、读取接口和输出序号契约。
 */
#pragma once
#include <plugin_runtime/ui/output.hpp>
#include <QMap>
#include <QStringList>
#include <algorithm>
#include <functional>
#include <memory>
#include <set>
#include <vector>

namespace plugin_runtime::ui::detail {
enum class LogRunState { Active, Ended, Unconfirmed };
struct LogRun {
    QString id, label;
    QString version;
    qint64 startedUtcMs = 0;
    std::optional<qint64> endedUtcMs;
    LogRunState state = LogRunState::Unconfirmed;
};
enum class LogSeverity : int { Trace = -2, Debug = -1, Info = 0, Warning = 1, Error = 2 };
struct LogRecord {
    OutputEntry entry;
    QString sourceId, sourceName;
    qint64 utcMs = 0;
    quint64 eventId = 0;
    std::optional<OperationId> notification{};
    std::optional<LogSeverity> severity{};
    QString moduleId{}, moduleVersion{}, instanceKey{}, diagnosticCode{};
    std::optional<std::uint64_t> generation{};
    std::optional<std::uint64_t> sourceSequence{};
    std::optional<OperationId> operation{};
};

inline LogSeverity logSeverity(const LogRecord& record)
{
    return record.severity.value_or(static_cast<LogSeverity>(record.entry.level));
}
struct LogSource {
    QString name;
    std::set<std::pair<InstanceId, Epoch>> identities;
    std::set<QString> instanceKeys;
    std::set<LogSeverity> levels;
    quint64 firstEvent = 0, lastEvent = 0;
};
using LogSourceCatalog = QMap<QString, LogSource>;

inline void collectLogSource(LogSourceCatalog& catalog, const LogRecord& row)
{
    auto& source = catalog[row.sourceId];
    source.name = row.sourceName;
    if (const auto& owner = row.entry.owner)
        source.identities.emplace(owner->instance, owner->epoch);
    if (!row.instanceKey.isEmpty())
        source.instanceKeys.insert(row.instanceKey);
    source.levels.insert(logSeverity(row));
    source.firstEvent = source.firstEvent ? std::min(source.firstEvent, row.eventId) : row.eventId;
    source.lastEvent = std::max(source.lastEvent, row.eventId);
}
struct LogSourceResult {
    LogSourceCatalog sources;
    QString warning;  // 非空时仍可使用成功解码的来源。
};
struct LogLossRange {
    quint64 first = 0, last = 0;
};
struct LogPersistence {
    quint64 accepted = 0, written = 0, confirmed = 0, discarded = 0, unconfirmed = 0;
    quint64 queued = 0, queuedBytes = 0, peakQueued = 0, peakQueuedBytes = 0;
    qint64 retainedBytes = 0;
    quint64 prunedSegments = 0;
    bool lossRangesIncomplete = false;
    std::vector<LogLossRange> losses;
    QString problem;
    QString retentionNotice;
};

class DesktopLogQuery;

/** Desktop-facing view of one run. Calls dispatch to the plugin that owns the writer. */
class DesktopArchive {
public:
    virtual ~DesktopArchive() = default;
    virtual QString currentRun() const = 0;
    virtual QString directory() const = 0;
    /** @brief 返回指定运行所在的归档根。已清理或缺失的历史运行返回空。 */
    virtual QString directoryFor(const QString& run) const = 0;
    /** @brief 返回工作区与用户数据中的归档根，供导出前保护归档文件。 */
    virtual const QStringList& readDirectories() const = 0;
    virtual QString error() const = 0;
    virtual LogPersistence persistence() const = 0;
    virtual QString scanDescending(const QString& run, quint64 beforeExclusive,
                                   const std::function<bool(const LogRecord&)>& visitor) const = 0;
    virtual quint64 acceptedThrough(const QString& run) const = 0;
    virtual std::vector<LogRun> runs() const = 0;
    virtual const DesktopLogQuery& query() const = 0;
    virtual quint64 append(const OutputEntry& entry, const QString& sourceId, const QString& sourceName, qint64 utcMs,
                           std::optional<OperationId> notification = {}) = 0;
    virtual quint64 append(LogRecord record) = 0;
    /** Reserve an output sequence before a publication is committed or discarded. */
    virtual Result<std::uint64_t> reserveSequence() = 0;
    /** @brief 刚恢复的写入器从桌面内存记录之后分配输出号，已写入的归档拒绝重设。 */
    virtual Result<void> advanceSequence(std::uint64_t floor) = 0;
    using PlatformObserver = std::function<void(const LogRecord&)>;
    /** Observe platform records after archive admission on the application thread. */
    virtual Result<void> subscribePlatform(PlatformObserver observer) = 0;
    virtual void unsubscribePlatform() = 0;
    virtual std::vector<std::pair<QString, LogRecord>> recentNotifications(std::size_t limit) const = 0;
    virtual LogSourceResult sourceCatalog(const QString& run) const = 0;
    virtual std::optional<LogRecord> locate(const QString& run, std::uint64_t sourceSequence) const = 0;
};
using DesktopArchiveHandle = std::shared_ptr<DesktopArchive>;
}
