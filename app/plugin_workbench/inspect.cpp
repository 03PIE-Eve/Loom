/** @file inspect.cpp
 * @brief 离线读取产品装配与工作区声明，省略插件配置正文。
 */
#include "bundle_overlays.hpp"
#include "desktop_selection.hpp"
#include "distribution_identity.hpp"
#include "workspace_source.hpp"
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <iostream>

using namespace plugin_runtime;
using namespace plugin_runtime::workbench;

namespace {
/** @brief 输出受控的阶段和错误码，错误原文可能包含配置负载。 */
QJsonObject diagnostic(const char* subject, const ErrorInfo& error)
{
    return {{"subject", QLatin1String(subject)}, {"phase", QString::fromStdString(error.phase)},
            {"code", static_cast<int>(error.code)}};
}

/** @brief 读取静态观测结果，各来源的失效单独记录。 */
QJsonObject inspect(const QString& installation, const QString& data, const QDir& workspace)
{
    constexpr const char* contract = PLUGIN_RUNTIME_BUNDLE_CONTRACT;
    const auto profile = ProductProfile::read(installation);
    const auto overlays = BundleOverlays(data, installation, QLatin1String(contract)).state();
    QJsonArray packages, errors, entries;
    QString defaultDesktop;
    if (profile.hasValue()) {
        const auto& product = profile.value();
        defaultDesktop = product.plugin(ProductRole::Desktop).moduleId;
        for (const auto role : {ProductRole::Logs, ProductRole::Extensions, ProductRole::Desktop}) {
            const auto& slot = product.plugin(role);
            const auto pin = product.placeholder(role);
            const auto archived = product.package(role);
            const bool compatible = archived.hasValue() && archived.value().workbenchContract == QLatin1String(contract);
            if (!archived.hasValue()) errors.append(diagnostic("installerPackage", archived.error()));
            else if (!compatible) errors.append(diagnostic("installerPackage", makeError(ErrorCode::AbiMismatch, {})));
            QJsonObject package{{"role", slot.role}, {"moduleId", slot.moduleId}, {"pluginId", slot.pluginId},
                {"source", QDir(installation).absoluteFilePath("system/packages/" + slot.archive)},
                {"version", pin.version}, {"sha256", pin.packageHash}, {"archiveVerified", archived.hasValue()},
                {"contractCompatible", compatible}};
            packages.append(package);
        }
    } else errors.append(diagnostic("profile", profile.error()));

    const DesktopSelection selection(extensions::Catalog::defaultRoot(), defaultDesktop);
    const auto preference = selection.preference();
    QJsonObject desktop;
    if (preference.hasValue())
        desktop = {{"requested", preference.value().module}, {"starting", preference.value().starting}};
    else errors.append(diagnostic("desktopPreference", preference.error()));

    QJsonObject updates;
    if (overlays.hasValue()) {
        const auto& value = overlays.value();
        updates = {{"confirmed", value.confirmed}, {"pending", value.pending}, {"testing", value.testing}};
    } else errors.append(diagnostic("bundleOverlays", overlays.error()));

    const auto workspaceFile = workspace.absoluteFilePath("session.yaml");
    const QFileInfo directory(workspace.absolutePath());
    QString workspaceStatus = QStringLiteral("missing");
    QJsonObject modules;
    if (directory.exists() || directory.isSymLink()) {
        const auto source = readWorkspaceSource(workspace, loader::emptyWorkspaceYaml);
        if (!source.hasValue()) {
            workspaceStatus = QStringLiteral("invalid");
            errors.append(diagnostic("workspace", source.error()));
        } else if (source.value().disk.version.exists) {
            workspaceStatus = QStringLiteral("read");
            const auto& target = source.value().target;
            const auto identities = checkWorkspaceIdentities(target, profile.hasValue() ? &profile.value() : nullptr);
            if (!identities.hasValue()) {
                workspaceStatus = QStringLiteral("invalid");
                errors.append(diagnostic("workspace", identities.error()));
            }
            for (const auto& module : target.structure().modules())
                modules.insert(QString::fromStdString(module.first), QString::fromStdString(module.second));
            for (const auto& entry : target.structure().entries()) {
                entries.append(QJsonObject{{"path", QString::fromStdString(entry.first)},
                    {"pluginId", QString::fromStdString(entry.second.plugin)},
                    {"module", QString::fromStdString(entry.second.module)}, {"disabled", entry.second.effectiveDisabled}});
            }
        }
    }
    return {{"formatVersion", 1}, {"workspace", QJsonObject{{"source", workspaceFile}, {"status", workspaceStatus},
                {"modules", modules}, {"entries", entries}}},
            {"installerPackages", packages}, {"bundleOverlays", updates}, {"desktopPreference", desktop},
            {"runtime", QStringLiteral("notVerified")}, {"diagnostics", errors}};
}

/** @brief 人读输出使用和 JSON 相同的观察结果。 */
void print(const QJsonObject& value)
{
    const auto workspace = value.value("workspace").toObject();
    std::cout << "Workspace " << workspace.value("source").toString().toStdString()
              << " (" << workspace.value("status").toString().toStdString() << ")\n";
    for (const auto& row : workspace.value("entries").toArray()) {
        const auto entry = row.toObject();
        std::cout << "  " << entry.value("path").toString().toStdString() << "  "
                  << entry.value("pluginId").toString().toStdString() << "  "
                  << (entry.value("disabled").toBool() ? "disabled" : "enabled") << '\n';
    }
    const auto modules = workspace.value("modules").toObject();
    for (auto it = modules.constBegin(); it != modules.constEnd(); ++it)
        std::cout << "  Module " << it.key().toStdString() << "  " << it.value().toString().toStdString() << '\n';
    for (const auto* section : {"installerPackages", "bundleOverlays", "desktopPreference", "diagnostics"}) {
        const auto item = value.value(QLatin1String(section));
        const auto document = item.isArray() ? QJsonDocument(item.toArray()) : QJsonDocument(item.toObject());
        std::cout << section << '\n' << document.toJson(QJsonDocument::Indented).constData();
    }
    std::cout << "Runtime state requires a running workbench.\n";
}
}

/** @brief 运行离线装配诊断；参数错误返回 2，输入诊断返回 1。 */
int main(int argc, char** argv)
{
    QCoreApplication application(argc, argv);
    application.setApplicationName(QLatin1String(plugin_runtime::workbench::distribution::dataDirectory));
    QCommandLineParser parser;
    parser.setApplicationDescription("Inspect installed workbench components and workspace declarations offline.");
    parser.addHelpOption();
    parser.addOption({"workspace", "Workspace directory.", "directory"});
    parser.addOption({"json", "Write a versioned JSON report."});
    if (!parser.parse(application.arguments())) {
        std::cerr << parser.errorText().toStdString() << '\n';
        return 2;
    }
    if (parser.isSet("help")) parser.showHelp();
    if (!parser.positionalArguments().isEmpty() || parser.value("workspace").isEmpty()) parser.showHelp(2);
    const auto result = inspect(QCoreApplication::applicationDirPath(),
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation), QDir(parser.value("workspace")));
    if (parser.isSet("json")) std::cout << QJsonDocument(result).toJson(QJsonDocument::Indented).constData();
    else print(result);
    return result.value("diagnostics").toArray().isEmpty() ? 0 : 1;
}
