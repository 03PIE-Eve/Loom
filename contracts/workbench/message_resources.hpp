#pragma once
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QVariant>

namespace plugin_runtime::detail {
inline constexpr int maxMessageBytes = 512 * 1024;
inline constexpr char messageSourcesProperty[] = "plugin_runtime.messages.sources";
inline constexpr char packageMessageTarget[] = "org.pluginruntime.packages";
inline constexpr char packageMessageContext[] = "PluginRuntimePackages";
inline constexpr char packageMessagePath[] = "system/packages/messages.en.json";

inline QJsonObject readMessageFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const auto bytes = file.read(maxMessageBytes + 1);
    if (file.error() != QFileDevice::NoError || bytes.size() > maxMessageBytes) return {};
    const auto utf8 = bytes.startsWith("\xef\xbb\xbf") ? bytes.mid(3) : bytes;
    if (QString::fromUtf8(utf8).toUtf8() != utf8) return {};
    return QJsonDocument::fromJson(utf8).object();
}

inline const QJsonObject& packageMessageDefaults()
{
    static const QJsonObject empty;
    if (!QCoreApplication::instance()) return empty;
    static const auto messages = readMessageFile(QDir(QCoreApplication::applicationDirPath()).filePath(packageMessagePath));
    return messages;
}

inline QJsonObject defaultMessagesForTarget(const QString& target)
{
    if (target == QLatin1String(packageMessageTarget)) return packageMessageDefaults();
    const auto application = QCoreApplication::instance();
    if (!application) return {};
    return application->property(messageSourcesProperty).value<QJsonObject>().value(target).toObject();
}

inline bool matchingMessageArguments(const QString& english, const QString& translation)
{
    if (!english.contains(QLatin1Char('%')) && !translation.contains(QLatin1Char('%'))) return true;
    const auto formatArguments = [](const QString& text) {
        static const QRegularExpression argument(QStringLiteral("%L?[1-9][0-9]?(?![0-9])"));
        QSet<QString> arguments;
        auto matches = argument.globalMatch(text);
        while (matches.hasNext()) arguments.insert(matches.next().captured());
        return arguments;
    };
    return formatArguments(english) == formatArguments(translation);
}
}
