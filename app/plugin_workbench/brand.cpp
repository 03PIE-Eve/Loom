#include "brand.hpp"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPixmap>
#include <QVariant>

namespace plugin_runtime::workbench {
namespace {
QJsonObject readBrand(const QDir& directory)
{
    QFile file(directory.filePath("brand.json"));
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}
}

void applyBrand(QApplication& application, const QDir& defaults, const QDir& overrides)
{
    const auto supplied = readBrand(defaults);
    const auto local = readBrand(overrides);
    const auto text = [&](const char* key, const QString& fallback) {
        for (const auto* fields : {&local, &supplied}) {
            const auto value = fields->value(key).toString().trimmed();
            if (!value.isEmpty()) return value;
        }
        return fallback;
    };
    const auto icon = [&](const char* filename) {
        for (const auto* directory : {&overrides, &defaults}) {
            const QPixmap pixmap(directory->filePath(filename));
            if (!pixmap.isNull()) return QIcon(pixmap);
        }
        return QIcon{};
    };
    application.setApplicationDisplayName(text("name", QStringLiteral("Plugin Workbench")));
    application.setProperty("workbench.brand.studio", text("studio", {}));
    application.setWindowIcon(icon("app-icon.png"));
    application.setProperty("workbench.brand.light", icon("mark-light.png"));
    application.setProperty("workbench.brand.dark", icon("mark-dark.png"));
}
}
