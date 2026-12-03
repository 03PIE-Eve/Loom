#pragma once
#include "builtin_ids.hpp"
#include "message_resources.hpp"
#include <QTranslator>
#include <utility>

namespace plugin_runtime {
namespace detail {
enum class MessageCatalog { Startup, Desktop, Logs, Workspace, Packages };
inline constexpr MessageCatalog messageCatalogs[] = {
    MessageCatalog::Startup, MessageCatalog::Desktop, MessageCatalog::Logs, MessageCatalog::Workspace, MessageCatalog::Packages
};
inline constexpr char bundleMessagesProperty[] = "plugin_runtime.bundled.messages";

inline const char* messageContext(MessageCatalog catalog)
{
    switch (catalog) {
    case MessageCatalog::Startup: return "PluginRuntimeStartup";
    case MessageCatalog::Desktop: return "PluginRuntimeDesktop";
    case MessageCatalog::Logs: return "PluginRuntimeRuntimeLogs";
    case MessageCatalog::Workspace: return "PluginRuntimeWorkspaceExtensions";
    case MessageCatalog::Packages: return packageMessageContext;
    }
    return "";
}

inline const char* messageTarget(MessageCatalog catalog)
{
    switch (catalog) {
    case MessageCatalog::Startup: return workbench::startupModuleId;
    case MessageCatalog::Desktop: return workbench::desktopModuleId;
    case MessageCatalog::Logs: return workbench::desktopLogModuleId;
    case MessageCatalog::Workspace: return workbench::workspaceExtensionsModuleId;
    case MessageCatalog::Packages: return packageMessageTarget;
    }
    return "";
}

inline QJsonObject readMessageDefaults(const char* path, const char* module = nullptr)
{
    const QDir application(QCoreApplication::applicationDirPath());
    if (module) {
        const auto messages = QCoreApplication::instance()->property(bundleMessagesProperty).value<QJsonObject>();
        const auto overlay = messages.value(QLatin1String(module)).toObject();
        if (!overlay.isEmpty()) return overlay;
    }
    return readMessageFile(application.filePath(QLatin1String(path)));
}

inline QJsonObject messageDefaults(MessageCatalog catalog)
{
    if (!QCoreApplication::instance()) return {};
    const auto registered = defaultMessagesForTarget(QLatin1String(messageTarget(catalog)));
    if (!registered.isEmpty()) return registered;
    switch (catalog) {
    case MessageCatalog::Startup: {
        static const auto messages = readMessageDefaults("system/startup/messages.en.json");
        return messages;
    }
    case MessageCatalog::Desktop: {
        static const auto messages = readMessageDefaults("system/desktop/messages.en.json", workbench::desktopModuleId);
        return messages;
    }
    case MessageCatalog::Logs: {
        static const auto messages = readMessageDefaults("system/runtime-logs/messages.en.json", workbench::desktopLogModuleId);
        return messages;
    }
    case MessageCatalog::Workspace: {
        static const auto messages = readMessageDefaults("system/workspace-extensions/messages.en.json", workbench::workspaceExtensionsModuleId);
        return messages;
    }
    case MessageCatalog::Packages: break;
    }
    return {};
}

inline QString messageText(MessageCatalog catalog, const char* id)
{
    const auto key = QString::fromUtf8(id);
    if (!QCoreApplication::instance()) return key;
    const auto text = QCoreApplication::translate(messageContext(catalog), id);
    if (text != key) return text;
    const auto english = messageDefaults(catalog).value(key).toString();
    return english.isEmpty() ? key : english;
}

/** Override each plugin's English defaults with the selected language snapshot. */
class DesktopMessageTranslator : public QTranslator {
public:
    explicit DesktopMessageTranslator(QJsonObject overrides = {})
        : overrides_(std::move(overrides)) {}

    bool isEmpty() const override { return false; }

    QString translate(const char* context, const char* source, const char*, int) const override
    {
        for (const auto catalog : messageCatalogs)
            if (QLatin1String(context) == QLatin1String(messageContext(catalog)))
                return message(catalog, QString::fromUtf8(source));
        return {};
    }

protected:
    QString message(MessageCatalog catalog, const QString& id) const
    {
        const auto english = messageDefaults(catalog).value(id).toString();
        if (english.isEmpty()) return {};
        const auto translated = overrides_.value(QLatin1String(messageTarget(catalog))).toObject().value(id).toString();
        return !translated.isEmpty() && matchingMessageArguments(english, translated) ? translated : english;
    }

private:
    QJsonObject overrides_;
};
}

inline QString startupText(const char* id)
{
    return detail::messageText(detail::MessageCatalog::Startup, id);
}

inline QString desktopText(const char* id)
{
    return detail::messageText(detail::MessageCatalog::Desktop, id);
}

inline QString logText(const char* id)
{
    return detail::messageText(detail::MessageCatalog::Logs, id);
}

inline QString workspaceText(const char* id)
{
    return detail::messageText(detail::MessageCatalog::Workspace, id);
}
}
