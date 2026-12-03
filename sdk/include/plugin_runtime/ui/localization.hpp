#pragma once
#include <QJsonObject>
#include <QString>

namespace plugin_runtime::ui {
inline constexpr char localizationService[] = "ui.localization";

/** @brief Value snapshot of an active plugin module's messages for this workbench session. */
struct Localization {
    QString locale;
    QJsonObject messages;

    QString text(const QString& id) const
    {
        const auto message = messages.value(id).toString();
        return message.isEmpty() ? id : message;
    }
};

class LocalizationService {
public:
    virtual ~LocalizationService() = default;

    /** @brief Read an active business or external desktop module using its exact ID from module.json. */
    virtual Localization forModule(const QString& moduleId) const = 0;
};
}
