/** @brief Value filters, cursors and the live archive's query interface. */
#pragma once
#include "desktop_archive.hpp"
#include "desktop_text.hpp"
#include <QDateTime>

class QIODevice;

namespace plugin_runtime::ui::detail {
inline constexpr int defaultLogPageSize = 200;

struct LogFilter {
    QString sourceId, text;
    std::optional<InstanceId> instance{};
    std::optional<Epoch> epoch{};
    std::optional<qint64> fromUtcMs, throughUtcMs;
    std::optional<LogSeverity> minimumSeverity;
    QString moduleVersion;
    QString moduleId, instanceKey, channel;
};

struct LogPosition {
    QString run;
    quint64 through = 0;
};

struct LogCursor {
    LogPosition position() const { return {run, through}; }
    QString run;
    LogFilter filter;
    quint64 through = 0;
    quint64 before = 0;
};

struct LogQueryPage {
    std::vector<LogRecord> rows;
    std::optional<LogCursor> older;
    std::vector<LogLossRange> missing, expired;
    QString warning;
    bool missingIncomplete = false;
};

enum class LogLookupStatus { Found, NotFound, Expired, Unavailable };
struct LogLookup {
    LogLookupStatus status = LogLookupStatus::NotFound;
    std::optional<LogRecord> record;
    std::optional<LogCursor> neighborhood;
    QString warning;
};

class DesktopLogQuery {
public:
    virtual ~DesktopLogQuery() = default;
    virtual LogCursor begin(const QString& run, const LogFilter& filter = {}, quint64 before = 0) const = 0;
    virtual LogQueryPage page(const LogCursor& cursor, int limit = defaultLogPageSize) const = 0;
    virtual LogLookup locate(const QString& run, quint64 eventId) const = 0;
    virtual bool exportText(const LogCursor& cursor, QIODevice& output, QString& error) const = 0;
};

inline QString logicalLogChannel(const LogRecord& row)
{
    const auto channel = QString::fromStdString(row.entry.channel);
    if (!row.entry.owner)
        return channel;
    const auto scope = QString("%1/%2/").arg(row.entry.owner->instance.value()).arg(row.entry.owner->epoch);
    for (const auto* transport : {"plugin/", "native/"}) {
        const auto prefix = QString::fromLatin1(transport) + scope;
        if (channel.startsWith(prefix))
            return channel.mid(prefix.size());
    }
    return channel;
}

inline bool logMatches(const LogRecord& row, const LogFilter& filter)
{
    const auto& entry = row.entry;
    return (filter.sourceId.isEmpty() || filter.sourceId == row.sourceId) &&
           (!filter.minimumSeverity || logSeverity(row) >= *filter.minimumSeverity) &&
           (!filter.instance || (entry.owner && entry.owner->instance == *filter.instance)) &&
           (!filter.epoch || (entry.owner && entry.owner->epoch == *filter.epoch)) &&
           (!filter.fromUtcMs || row.utcMs >= *filter.fromUtcMs) &&
           (!filter.throughUtcMs || row.utcMs <= *filter.throughUtcMs) &&
           (filter.moduleVersion.isEmpty() || filter.moduleVersion == row.moduleVersion) &&
           (filter.moduleId.isEmpty() || filter.moduleId == row.moduleId) &&
           (filter.instanceKey.isEmpty() || filter.instanceKey == row.instanceKey) &&
           (filter.channel.isEmpty() || filter.channel == logicalLogChannel(row)) &&
           (filter.text.isEmpty() || QString::fromStdString(entry.text).contains(filter.text, Qt::CaseInsensitive));
}

inline QString formatLogText(const LogRecord& row)
{
    const auto& entry = row.entry;
    const char* level = "INFO";
    switch (logSeverity(row)) {
    case LogSeverity::Trace: level = "TRACE"; break;
    case LogSeverity::Debug: level = "DEBUG"; break;
    case LogSeverity::Info: break;
    case LogSeverity::Warning: level = "WARN"; break;
    case LogSeverity::Error: level = "ERROR"; break;
    }
    return QString("[%1] %2 [%3] %4%5  %6")
        .arg(entry.sequence)
        .arg(QDateTime::fromMSecsSinceEpoch(row.utcMs).toString("HH:mm:ss.zzz"), QString::fromLatin1(level),
             row.sourceId == "platform" ? plugin_runtime::logText("logs.platform") : row.sourceName,
             entry.owner ? QString(" #%1/%2").arg(entry.owner->instance.value()).arg(entry.owner->epoch) : QString{},
             QString::fromStdString(entry.text));
}
} // namespace plugin_runtime::ui::detail
