#include "product_profile.hpp"
#include "desktop_text.hpp"
#include "package_p.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <iterator>

namespace plugin_runtime::workbench {
namespace {
constexpr std::array<const char*, 3> roleNames{"runtime-logs", "workspace-extensions", "desktop"};
constexpr char invalidProfile[] = "WORKBENCH_PRODUCT_PROFILE_INVALID";
constexpr int maxProfileBytes = 16384;

ErrorInfo profileError()
{
    auto error = makeError(ErrorCode::ConfigInvalid, startupText(invalidProfile).toStdString());
    error.phase = invalidProfile;
    return error;
}

QJsonObject readObject(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const auto bytes = file.read(maxProfileBytes + 1);
    return file.error() == QFileDevice::NoError && bytes.size() <= maxProfileBytes
        ? QJsonDocument::fromJson(bytes).object() : QJsonObject{};
}

bool validBasename(const QString& name, const QString& extension)
{
    static const QRegularExpression namePattern(QStringLiteral("\\A[A-Za-z0-9][A-Za-z0-9_-]*(?:[.][A-Za-z0-9_-]+)*\\z"));
    static const QRegularExpression device(QStringLiteral("\\A(?:con|prn|aux|nul|com[1-9]|lpt[1-9])\\z"),
                                           QRegularExpression::CaseInsensitiveOption);
    return name.size() <= 128 && name.endsWith(extension, Qt::CaseInsensitive) && namePattern.match(name).hasMatch() &&
        !device.match(name.section(QLatin1Char('.'), 0, 0)).hasMatch();
}
}

Result<ProductPlugins> readProductPlugins(const QDir& packages)
{
    using Output = Result<ProductPlugins>;
    const auto document = readObject(packages.filePath("default-plugins.json"));
    const auto entries = document.value("plugins").toArray();
    if (document.size() != 2 || document.value("formatVersion") != QJsonValue(1) || entries.size() != int(roleNames.size()))
        return Output::failure(profileError());
    ProductPlugins plugins;
    QSet<QString> modules, pluginIds, archives;
    for (const auto& entry : entries) {
        const auto object = entry.toObject();
        const auto role = object.value("role").toString();
        const auto expected = std::find_if(roleNames.begin(), roleNames.end(), [&](const char* name) { return role == QLatin1String(name); });
        if (object.size() != 7 || expected == roleNames.end()) return Output::failure(profileError());
        const auto index = static_cast<std::size_t>(expected - roleNames.begin());
        auto& slot = plugins[index];
        const auto module = object.value("moduleId").toString();
        const auto pluginId = object.value("pluginId").toString();
        const auto archive = object.value("archive").toString();
        const auto library = object.value("library").toString();
        const auto source = extensions::detail::readUpdateSource(QJsonObject{{"repository", object.value("repository")},
            {"repositoryId", object.value("repositoryId")}});
        const auto moduleKey = module.toCaseFolded(), pluginKey = pluginId.toCaseFolded(), archiveKey = archive.toCaseFolded();
        if (!slot.role.isEmpty() || !extensions::detail::validPackageId(module) || !extensions::detail::validPackageId(pluginId) ||
            !validBasename(archive, QStringLiteral(".pluginpkg")) || !validBasename(library, QStringLiteral(".dll")) ||
            !source.hasValue() || modules.contains(moduleKey) || pluginIds.contains(pluginKey) || archives.contains(archiveKey))
            return Output::failure(profileError());
        modules.insert(moduleKey);
        pluginIds.insert(pluginKey);
        archives.insert(archiveKey);
        slot = {role, module, pluginId, archive, library,
            index == static_cast<std::size_t>(ProductRole::Desktop) ? QStringLiteral("desktop") : QStringLiteral("service"),
            source.value()};
    }
    return Output::success(std::move(plugins));
}

Result<extensions::Package> ProductProfile::inspect(std::size_t index) const
{
    const auto& identity = plugins_[index];
    const auto& pin = pins_[index];
    auto package = extensions::Catalog::previewBundled(directory_.filePath(identity.archive));
    if (!package.hasValue()) {
        auto error = package.error();
        error.phase = invalidProfile;
        error.message = identity.archive.toStdString() + ": " + error.message;
        return Result<extensions::Package>::failure(std::move(error));
    }
    if (package.value().moduleId != identity.moduleId || package.value().pluginId != identity.pluginId ||
        package.value().kind != identity.kind || package.value().version != pin.version || package.value().packageHash != pin.digest ||
        !package.value().updateSource || *package.value().updateSource != identity.source)
        return Result<extensions::Package>::failure(profileError());
    auto verified = std::move(package).value();
    verified.manifestPath.clear();
    return Result<extensions::Package>::success(std::move(verified));
}

Result<extensions::Package> ProductProfile::logs() const
{
    return package(ProductRole::Logs);
}

Result<extensions::Package> ProductProfile::package(ProductRole role) const
{
    return inspect(static_cast<std::size_t>(role));
}

extensions::Package ProductProfile::placeholder(ProductRole role) const
{
    const auto index = static_cast<std::size_t>(role);
    const auto& slot = plugins_[index];
    const auto& pin = pins_[index];
    extensions::Package package;
    package.moduleId = slot.moduleId;
    package.pluginId = slot.pluginId;
    package.kind = slot.kind;
    package.name = slot.moduleId;
    package.version = pin.version;
    package.packageHash = pin.digest;
    package.updateSource = slot.source;
    return package;
}

Result<ProductProfile> ProductProfile::read(const QString& applicationDirectory)
{
    using Output = Result<ProductProfile>;
    ProductProfile result(QDir(QDir(applicationDirectory).filePath("system/packages")));
    auto plugins = readProductPlugins(result.directory_);
    if (!plugins.hasValue()) return Output::failure(plugins.error());
    result.plugins_ = std::move(plugins).value();
    const auto profile = readObject(result.directory_.filePath("profile.json"));
    const auto bundles = profile.value("bundles").toArray();
    if (profile.size() != 2 || profile.value("formatVersion") != QJsonValue(2) || bundles.size() != int(result.plugins_.size()))
        return Output::failure(profileError());
    static const QRegularExpression version(QStringLiteral("\\A(?:0|[1-9][0-9]*)(?:\\.(?:0|[1-9][0-9]*)){2}\\z"));
    static const QRegularExpression digest(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    for (const auto& item : bundles) {
        const auto entry = item.toObject();
        const auto role = entry.value("role").toString();
        const auto found = std::find_if(result.plugins_.cbegin(), result.plugins_.cend(), [&](const auto& bundled) {
            return role == bundled.role;
        });
        if (found == result.plugins_.cend() || entry.size() != 4 || entry.value("archive").toString() != found->archive)
            return Output::failure(profileError());
        auto& pin = result.pins_[static_cast<std::size_t>(found - result.plugins_.cbegin())];
        const auto proposedVersion = entry.value("version").toString();
        const auto proposedDigest = entry.value("sha256").toString();
        if (!pin.version.isEmpty() || proposedVersion.size() > 64 || !version.match(proposedVersion).hasMatch() ||
            !digest.match(proposedDigest).hasMatch())
            return Output::failure(profileError());
        pin = {proposedVersion, proposedDigest};
    }
    return Output::success(std::move(result));
}

bool ProductProfile::reserves(const QString& module, const QString& pluginId) const
{
    return std::any_of(plugins_.cbegin(), plugins_.cend(), [&](const auto& slot) {
        return slot.moduleId.compare(module, Qt::CaseInsensitive) == 0 || slot.pluginId.compare(pluginId, Qt::CaseInsensitive) == 0;
    });
}

Result<QVector<DefaultExtension>> ProductProfile::defaultExtensions() const
{
    using Output = Result<QVector<DefaultExtension>>;
    const auto path = directory_.filePath("default-extensions.json");
    if (!QFileInfo::exists(path)) return Output::success({});
    const auto document = readObject(path);
    const auto entries = document.value("extensions");
    if (document.size() != 2 || document.value("formatVersion") != QJsonValue(1) || !entries.isArray() ||
        entries.toArray().size() > 32) return Output::failure(profileError());

    static const QRegularExpression digest(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    QSet<QString> archives;
    for (const auto& slot : plugins_) archives.insert(slot.archive.toCaseFolded());
    QVector<DefaultExtension> result;
    for (const auto& entry : entries.toArray()) {
        const auto object = entry.toObject();
        const auto archive = object.value("archive").toString();
        const auto sha256 = object.value("sha256").toString();
        if (object.size() != 2 || !validBasename(archive, QStringLiteral(".pluginpkg")) || archives.contains(archive.toCaseFolded()) ||
            !digest.match(sha256).hasMatch()) return Output::failure(profileError());
        archives.insert(archive.toCaseFolded());
        result.append({directory_.absoluteFilePath(archive), sha256});
    }
    return Output::success(std::move(result));
}

Result<QVector<extensions::Package>> ProductProfile::load(const extensions::Package& logs) const
{
    using Output = Result<QVector<extensions::Package>>;
    QVector<extensions::Package> result{logs};
    for (std::size_t index = 1; index < pins_.size(); ++index) {
        auto package = inspect(index);
        if (!package.hasValue()) return Output::failure(package.error());
        result.append(std::move(package).value());
    }
    return Output::success(std::move(result));
}
}
