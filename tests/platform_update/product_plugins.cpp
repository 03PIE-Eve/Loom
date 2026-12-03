/** Verifies the installed registry against the real default plugin archive bytes. */
#include "desktop_selection.hpp"
#include "product_profile.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::workbench;

void require(bool condition, const char* description)
{
    if (!condition) throw std::runtime_error(description);
}

template<class T>
T checked(Result<T> result)
{
    if (!result.hasValue()) throw std::runtime_error(result.error().phase + " " + result.error().message);
    return std::move(result).value();
}

template<class T>
void rejected(const Result<T>& result)
{
    require(!result.hasValue() && result.error().phase == "WORKBENCH_PRODUCT_PROFILE_INVALID",
            "The launcher accepted an inconsistent product registry or profile.");
}

QJsonObject readObject(const QString& path)
{
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "Could not open the staged product registry or profile.");
    const auto json = QJsonDocument::fromJson(file.readAll()).object();
    require(!json.isEmpty() && file.error() == QFileDevice::NoError, "The staged registry or profile is invalid.");
    return json;
}

void writeObject(const QString& path, const QJsonObject& object)
{
    QSaveFile file(path);
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    require(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit(),
            "Could not write the product test fixture.");
}

QJsonObject changeDesktop(QJsonObject object, const char* entriesKey, const char* member, const QJsonValue& value)
{
    auto entries = object.value(QLatin1String(entriesKey)).toArray();
    for (auto it = entries.begin(); it != entries.end(); ++it) {
        auto entry = it->toObject();
        if (entry.value("role") != "desktop") continue;
        entry[QLatin1String(member)] = value;
        *it = entry;
        object[QLatin1String(entriesKey)] = entries;
        return object;
    }
    throw std::runtime_error("The fixture has no desktop role.");
}

QString archiveAlias(const QJsonObject& entry)
{
    return QStringLiteral("verified-") + entry.value("role").toString() + QStringLiteral(".pluginpkg");
}

void verifySelection(const QString& directory)
{
    const QString defaultModule = QStringLiteral("company.replacement.desktop");
    DesktopSelection selection(directory, defaultModule);
    require(checked(selection.requested()) == defaultModule && checked(selection.begin(true)) == defaultModule,
            "Safe start did not use the supplied default desktop.");
    require(selection.request(QStringLiteral("other.external.desktop")).hasValue() &&
            checked(selection.begin(false)) == QStringLiteral("other.external.desktop"),
            "Could not start the independent desktop trial fixture.");
    require(selection.recover().hasValue() && checked(selection.requested()) == defaultModule &&
            selection.selected() == defaultModule, "Desktop recovery lost its configured default.");
}

void verifyProductPlugins(const QString& runtime)
{
    const QDir input(QDir(runtime).filePath("system/packages"));
    auto config = readObject(input.filePath("default-plugins.json"));
    auto pins = readObject(input.filePath("profile.json"));
    const auto original = checked(ProductProfile::read(runtime));
    const auto verified = checked(original.load(checked(original.logs())));
    QTemporaryDir sandbox;
    require(sandbox.isValid(), "Could not create the isolated product registry fixture.");
    const QDir packages(sandbox.filePath("system/packages"));
    require(QDir().mkpath(packages.absolutePath()), "Could not create the isolated packages directory.");
    const auto configPath = packages.filePath("default-plugins.json"), profilePath = packages.filePath("profile.json");

    QJsonArray aliases, aliasPins;
    for (const auto& value : config.value("plugins").toArray()) {
        auto entry = value.toObject();
        const auto source = input.filePath(entry.value("archive").toString());
        const auto alias = archiveAlias(entry);
        require(QFile::copy(source, packages.filePath(alias)), "Could not stage verified bytes under the new archive name.");
        entry["archive"] = alias;
        aliases.prepend(entry);
    }
    for (const auto& value : pins.value("bundles").toArray()) {
        auto entry = value.toObject();
        entry["archive"] = archiveAlias(entry);
        aliasPins.append(entry);
    }
    config["plugins"] = aliases;
    pins["bundles"] = aliasPins;
    writeObject(configPath, config);
    writeObject(profilePath, pins);
    const auto profile = checked(ProductProfile::read(sandbox.path()));
    const auto packagesInOrder = checked(profile.load(checked(profile.logs())));
    require(packagesInOrder.size() == verified.size(), "The registry order lost a default role.");
    for (int index = 0; index < verified.size(); ++index)
        require(packagesInOrder[index].packageHash == verified[index].packageHash &&
                packagesInOrder[index].moduleId == verified[index].moduleId && packagesInOrder[index].pluginId == verified[index].pluginId,
                "Reordering the registry or renaming an archive changed the pinned role or bytes.");

    writeObject(configPath, changeDesktop(config, "plugins", "library", QStringLiteral("custom-desktop.dll")));
    const auto custom = checked(ProductProfile::read(sandbox.path()));
    require(custom.plugin(ProductRole::Desktop).library == "custom-desktop.dll" &&
            custom.plugin(ProductRole::Desktop).manifest() == "system/desktop/module.json",
            "The launcher failed to derive a valid library name from the registry.");
    verifySelection(sandbox.filePath("selection"));

    for (const auto& invalid : {
            changeDesktop(config, "plugins", "role", QStringLiteral("runtime-logs")),
            changeDesktop(config, "plugins", "moduleId", profile.plugin(ProductRole::Logs).moduleId.toUpper()),
            changeDesktop(config, "plugins", "pluginId", profile.plugin(ProductRole::Logs).pluginId.toUpper()),
            changeDesktop(config, "plugins", "archive", QStringLiteral("../escape.pluginpkg")),
            changeDesktop(config, "plugins", "library", QStringLiteral("NUL.dll"))}) {
        writeObject(configPath, invalid);
        rejected(ProductProfile::read(sandbox.path()));
    }

    writeObject(configPath, changeDesktop(config, "plugins", "moduleId", QStringLiteral("company.replacement.desktop")));
    auto mismatched = checked(ProductProfile::read(sandbox.path()));
    require(mismatched.reserves(QStringLiteral("COMPANY.REPLACEMENT.DESKTOP"), {}),
            "The launcher did not protect an alternative configured identity.");
    rejected(mismatched.load(checked(mismatched.logs())));
    writeObject(configPath, changeDesktop(config, "plugins", "repositoryId", 42));
    mismatched = checked(ProductProfile::read(sandbox.path()));
    rejected(mismatched.load(checked(mismatched.logs())));
    writeObject(configPath, config);

    writeObject(profilePath, changeDesktop(pins, "bundles", "archive", QStringLiteral("unexpected.pluginpkg")));
    rejected(ProductProfile::read(sandbox.path()));
    writeObject(profilePath, changeDesktop(pins, "bundles", "sha256", QString(64, QLatin1Char('0'))));
    mismatched = checked(ProductProfile::read(sandbox.path()));
    rejected(mismatched.load(checked(mismatched.logs())));
}
} // namespace

int main(int argc, char** argv)
{
    const QCoreApplication application(argc, argv);
    try {
        const auto arguments = application.arguments();
        require(arguments.size() == 2, "Specify the composed runtime root.");
        verifyProductPlugins(arguments.at(1));
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
