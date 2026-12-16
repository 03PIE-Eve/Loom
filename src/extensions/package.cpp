/** @file package.cpp
 * @brief Offline package inspection with kind-specific, closed member sets.
 */
#include "message_resources.hpp"
#include "package_p.hpp"
#include "builtin_ids.hpp"
#include <plugin_runtime/module/qt_manifest.hpp>
#include <miniz.h>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QVersionNumber>
#include <QtEndian>

namespace plugin_runtime::extensions::detail {
static ErrorInfo validationError(const char* id, const QString& argument, ErrorCode code = ErrorCode::ConfigInvalid)
{
    auto message = QString::fromLatin1(id);
    if (QCoreApplication::instance()) {
        const auto translated = QCoreApplication::translate(plugin_runtime::detail::packageMessageContext, id);
        const auto english = plugin_runtime::detail::packageMessageDefaults().value(message).toString();
        if (translated != message) message = translated;
        else if (!english.isEmpty()) message = english;
    }
    if (!argument.isNull() && message.contains(QStringLiteral("%1"))) message = message.arg(argument);
    return packageError(message, code);
}

ErrorInfo validationError(const char* id, ErrorCode code)
{
    return validationError(id, {}, code);
}

namespace {
constexpr int maxManifest = 64 * 1024;
constexpr int maxIcon = 256 * 1024;
constexpr int maxMarkdown = 256 * 1024;
constexpr int maxLibrary = 256 * 1024 * 1024;
constexpr int maxPackage = maxLibrary + 2 * 1024 * 1024;
constexpr int maxLocalizationFiles = 64;
constexpr int maxMessageEntries = 8192;
struct Entry { mz_uint index; mz_uint64 bytes; };

class Archive {
public:
    explicit Archive(const QByteArray& bytes)
        : open_(mz_zip_reader_init_mem(&zip_, bytes.constData(), static_cast<size_t>(bytes.size()), 0) != 0) {}
    ~Archive() { if (open_) mz_zip_reader_end(&zip_); }
    Archive(const Archive&) = delete;
    Archive& operator=(const Archive&) = delete;
    Result<void> index()
    {
        const auto count = mz_zip_reader_get_num_files(&zip_);
        if (!open_ || count < 1 || count > 8 + maxLocalizationFiles)
            return Result<void>::failure(validationError("package.invalidArchive"));
        for (mz_uint i = 0; i < count; ++i) {
            mz_zip_archive_file_stat stat{};
            const auto nameSize = mz_zip_reader_get_filename(&zip_, i, nullptr, 0);
            if (!mz_zip_reader_file_stat(&zip_, i, &stat) || nameSize < 2 || nameSize > 256 ||
                !stat.m_is_supported || stat.m_is_directory || stat.m_is_encrypted || !stat.m_uncomp_size ||
                stat.m_uncomp_size > maxLibrary || (stat.m_external_attr & 0x410u))
                return Result<void>::failure(validationError("package.unsupportedArchiveEntry"));
            const auto type = (stat.m_external_attr >> 16) & 0170000u;
            if (type && type != 0100000u)
                return Result<void>::failure(validationError("package.archiveLinksAndDevicesAreNotAccepted"));
            QByteArray name(static_cast<int>(nameSize), '\0');
            mz_zip_reader_get_filename(&zip_, i, name.data(), nameSize);
            name.chop(1);
            if (name.contains('\0') || name.contains('/') || name.contains('\\') || name.contains(':') ||
                entries.contains(name) || !mz_zip_validate_file(&zip_, i, MZ_ZIP_FLAG_VALIDATE_HEADERS_ONLY))
                return Result<void>::failure(validationError("package.invalidOrDuplicateZIPEntry"));
            entries.insert(name, {i, stat.m_uncomp_size});
        }
        return Result<void>::success();
    }
    Result<QByteArray> read(const QByteArray& name, int limit)
    {
        auto entry = entries.constFind(name);
        if (entry == entries.cend() || entry->bytes > static_cast<mz_uint64>(limit))
            return Result<QByteArray>::failure(validationError("package.missingOrOversized", QString::fromUtf8(name)));
        QByteArray data(static_cast<int>(entry->bytes), Qt::Uninitialized);
        if (!mz_zip_reader_extract_to_mem(&zip_, entry->index, data.data(), static_cast<size_t>(data.size()), 0))
            return Result<QByteArray>::failure(validationError("package.invalidCompressedEntryOrCRC"));
        return Result<QByteArray>::success(std::move(data));
    }
    Result<void> writeLibrary(const QByteArray& name, QFile& file)
    {
        const auto entry = entries.constFind(name);
        if (entry == entries.cend() || !file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            return Result<void>::failure(validationError("package.cannotStageTheDeclaredLibrary"));
        auto write = [](void* opaque, mz_uint64 offset, const void* bytes, size_t size) -> size_t {
            auto& stream = *static_cast<QFile*>(opaque);
            if (stream.pos() < 0 || static_cast<mz_uint64>(stream.pos()) != offset ||
                offset > maxLibrary || size > maxLibrary - offset)
                return 0;
            return stream.write(static_cast<const char*>(bytes), static_cast<qint64>(size)) ==
                static_cast<qint64>(size) ? size : 0;
        };
        if (!mz_zip_reader_extract_to_callback(&zip_, entry->index, write, &file, 0) || !file.flush())
            return Result<void>::failure(validationError("package.cannotExtractTheDeclaredLibrary"));
        file.close();
        return Result<void>::success();
    }
    Result<void> verifyLibrary(const QByteArray& name, const QString& expectedDigest)
    {
        const auto entry = entries.constFind(name);
        if (entry == entries.cend())
            return Result<void>::failure(validationError("package.packageContentsDifferFromTheDeclaredPayload"));
        struct Digest {
            QCryptographicHash hash{QCryptographicHash::Sha256};
            mz_uint64 bytes = 0;
        } digest;
        auto update = [](void* opaque, mz_uint64 offset, const void* bytes, size_t size) -> size_t {
            auto& state = *static_cast<Digest*>(opaque);
            if (offset != state.bytes || offset > maxLibrary || size > maxLibrary - offset)
                return 0;
            state.hash.addData(static_cast<const char*>(bytes), static_cast<int>(size));
            state.bytes += size;
            return size;
        };
        if (!mz_zip_reader_extract_to_callback(&zip_, entry->index, update, &digest, 0) || digest.bytes != entry->bytes)
            return Result<void>::failure(validationError("package.cannotExtractTheDeclaredLibrary"));
        if (digest.hash.result().toHex() != expectedDigest.toLatin1())
            return Result<void>::failure(validationError("package.packageContentsDifferFromTheDeclaredPayload"));
        return Result<void>::success();
    }
    QMap<QByteArray, Entry> entries;
private:
    mz_zip_archive zip_{};
    bool open_;
};

bool validText(const QString& value, int limit)
{
    if (value.trimmed().isEmpty() || value.size() > limit) return false;
    for (const auto ch : value) if (ch.category() == QChar::Other_Control || ch.category() == QChar::Other_Format) return false;
    return true;
}

QJsonObject objectFromUtf8(const QByteArray& bytes)
{
    const auto utf8 = bytes.startsWith("\xef\xbb\xbf") ? bytes.mid(3) : bytes;
    if (QString::fromUtf8(utf8).toUtf8() != utf8) return {};
    return QJsonDocument::fromJson(utf8).object();
}

bool stageFile(const QDir& destination, const QString& name, const QByteArray& bytes)
{
    QFile file(destination.filePath(name));
    return file.open(QIODevice::WriteOnly | QIODevice::NewOnly) &&
        file.write(bytes) == bytes.size() && file.flush();
}

ErrorInfo invalidLocalizations()
{
    return validationError("package.invalidLanguagePackMetadataOrTranslations");
}

bool validLocalizationFile(const QString& file)
{
    static const QRegularExpression name(QStringLiteral("\\Al10n\\.[a-z0-9][a-z0-9._-]*\\.json\\z"));
    return file.size() <= 128 && name.match(file).hasMatch();
}

Result<QByteArray> unpackLocalizations(Archive& archive, const QJsonObject& metadata, bool languagePack,
                                       int& expectedMembers)
{
    using Output = Result<QByteArray>;
    QMap<QString, QString> declarations;
    if (languagePack) {
        const auto translations = metadata.value("translations").toArray();
        if (metadata.contains("localizations") || translations.isEmpty() || translations.size() > maxLocalizationFiles)
            return Output::failure(invalidLocalizations());
        for (const auto value : translations) {
            const auto entry = value.toObject();
            const auto id = entry.value("id").toString();
            if (entry.size() != 2 || !validPackageId(id) || declarations.contains(id))
                return Output::failure(invalidLocalizations());
            declarations.insert(id, entry.value("path").toString());
        }
    } else {
        if (metadata.contains("translations")) return Output::failure(invalidLocalizations());
        if (!metadata.contains("localizations")) return Output::success({});
        const auto localizations = metadata.value("localizations").toObject();
        if (!localizations.contains("en") || localizations.size() > maxLocalizationFiles)
            return Output::failure(invalidLocalizations());
        for (auto entry = localizations.constBegin(); entry != localizations.constEnd(); ++entry) {
            if (entry.key() != "en" && !validLanguageLocale(entry.key()))
                return Output::failure(invalidLocalizations());
            declarations.insert(entry.key(), entry.value().toString());
        }
    }
    QJsonObject snapshot;
    QSet<QString> files;
    int bytesRemaining = maxLanguageBytes;
    for (auto entry = declarations.cbegin(); entry != declarations.cend(); ++entry) {
        const auto& file = entry.value();
        if (!validLocalizationFile(file) || files.contains(file))
            return Output::failure(invalidLocalizations());
        files.insert(file);
        const auto payload = archive.read(file.toLatin1(), bytesRemaining);
        if (!payload.hasValue()) return Output::failure(payload.error());
        const auto messages = objectFromUtf8(payload.value());
        if (messages.isEmpty()) return Output::failure(invalidLocalizations());
        snapshot.insert(entry.key(), messages);
        bytesRemaining -= payload.value().size();
    }
    auto bytes = QJsonDocument(snapshot).toJson(QJsonDocument::Compact);
    const auto validated = readLocalizationSnapshot(bytes, languagePack, true);
    if (!validated.hasValue()) return Output::failure(validated.error());
    expectedMembers += declarations.size();
    return Output::success(std::move(bytes));
}

bool webLink(const QString& text)
{
    if (!validText(text, 2048)) return false;
    const QUrl url(text, QUrl::StrictMode);
    return url.isValid() && (url.scheme() == "https" || url.scheme() == "http") &&
           !url.host().isEmpty() && !url.authority(QUrl::FullyEncoded).contains(QLatin1Char('@'));
}

bool readLink(QJsonValue value, QString& link, bool acceptsObject)
{
    if (value.isUndefined()) return true;
    if (acceptsObject && value.isObject()) value = value.toObject().value("url");
    link = value.toString();
    return webLink(link);
}

Result<void> readCompanions(const QJsonValue& rows, Package& p)
{
    const auto invalid = [] { return Result<void>::failure(validationError("package.invalidCompanion")); };
    if (p.kind == "language" || p.kind == "desktop" || !rows.isArray() || rows.toArray().size() > 32) return invalid();
    QSet<QString> modules;
    std::vector<PackageCompanion> selected;
    for (const auto& item : rows.toArray()) {
        const auto row = item.toObject();
        const auto id = row.value("moduleId").toString();
        const auto min = row.value("minVersion").toString();
        const auto max = row.value("maxVersion").toString();
        const auto optional = row.value("optional");
        const auto source = readUpdateSource(QJsonObject{{"repository", row.value("repository")},
                                                         {"repositoryId", row.value("repositoryId")}});
        if (row.size() != 6 || !source.hasValue() || !optional.isBool() || !validPackageId(id) || isReservedIdentity(id, {}) ||
            modules.contains(id.toLower()) || !validPackageVersion(min) || !validPackageVersion(max))
            return invalid();
        const auto lower = QVersionNumber::fromString(min);
        const auto upper = QVersionNumber::fromString(max);
        if (lower.toString() != min || upper.toString() != max || lower >= upper) return invalid();
        modules.insert(id.toLower());
        selected.push_back({id, source.value().repository, source.value().repositoryId, min, max, optional.toBool()});
    }
    p.companions = std::move(selected);
    return Result<void>::success();
}

Result<void> readResources(const QJsonObject& json, Package& p)
{
    if (json.contains("lifecycle") || json.contains("stateTransfer")) {
        p.lifecycle = json.value("lifecycle").toString();
        const auto transfer = json.value("stateTransfer");
        if (p.kind == "language" || (!transfer.isUndefined() && !transfer.isBool()) ||
            (p.lifecycle != "restartOnly" && p.lifecycle != "recreate" && p.lifecycle != "replaceWhenIdle") ||
            (transfer.toBool() && p.lifecycle != "replaceWhenIdle"))
            return Result<void>::failure(validationError("package.invalidWorkbenchCompatibility"));
        p.stateTransfer = transfer.toBool();
    }
    if (json.contains("companions")) {
        const auto companions = readCompanions(json.value("companions"), p);
        if (!companions.hasValue()) return companions;
    }
    if (json.contains("workbench")) {
        const auto workbench = json.value("workbench").toObject();
        static const QRegularExpression contract(QStringLiteral("\\A[1-9][0-9]{0,8}\\z"));
        p.workbenchVersion = workbench.value("version").toString();
        p.workbenchContract = workbench.value("contract").toString();
        if (p.kind == "language" || workbench.size() != 2 || !validPackageVersion(p.workbenchVersion) ||
            !contract.match(p.workbenchContract).hasMatch())
            return Result<void>::failure(validationError("package.invalidWorkbenchCompatibility"));
    }
    if (json.contains("updateSource")) {
        auto source = readUpdateSource(json.value("updateSource"));
        if (!source.hasValue()) return Result<void>::failure(source.error());
        p.updateSource = std::move(source).value();
    }
    if (json.contains("categories")) {
        const auto categories = json.value("categories");
        if (!categories.isArray() || categories.toArray().size() > 32)
            return Result<void>::failure(validationError("package.categoriesMustBeAnArrayOfAt"));
        for (const auto& entry : categories.toArray()) {
            const auto category = entry.toString().trimmed();
            if (!validText(entry.toString(), 64))
                return Result<void>::failure(validationError("package.invalidExtensionCategory"));
            if (!p.categories.contains(category, Qt::CaseInsensitive)) p.categories.append(category);
        }
    }
    if (!readLink(json.value("homepage"), p.homepage, false) ||
        !readLink(json.value("repository"), p.repository, true) ||
        !readLink(json.value("bugs"), p.issues, true))
        return Result<void>::failure(validationError("package.extensionResourceLinksMustBeHTTPS"));
    if (json.contains("license")) {
        p.license = json.value("license").toString();
        // Allow printable license identifiers and SPDX expressions, or a link to the license text.
        static const QRegularExpression expression(QStringLiteral("\\A[A-Za-z0-9(+][A-Za-z0-9 .()+-]*\\z"));
        if (!(validText(p.license, 256) && expression.match(p.license).hasMatch()) && !webLink(p.license))
            return Result<void>::failure(validationError("package.licenseMustBeALicenseExpressionOr"));
    }
    return Result<void>::success();
}
}

ErrorInfo packageError(const QString& message, ErrorCode code)
{
    auto value = makeError(code, message.toStdString());
    value.phase = "extensions.package";
    return value;
}

Result<UpdateSource> readUpdateSource(const QJsonValue& value)
{
    static const QRegularExpression repositoryPattern(QStringLiteral(
        "\\Ahttps://github\\.com/[A-Za-z0-9][A-Za-z0-9-]{0,38}/[A-Za-z0-9_.-]{1,100}\\z"),
        QRegularExpression::CaseInsensitiveOption);
    const auto source = value.toObject();
    const auto repository = source.value("repository").toString();
    const auto name = repository.section('/', -1);
    const auto rawId = source.value("repositoryId").toDouble();
    if (source.size() != 2 || !repositoryPattern.match(repository).hasMatch() ||
        name == "." || name == ".." || name.endsWith(".git", Qt::CaseInsensitive) ||
        !(rawId >= 1 && rawId < 9007199254740992.0) || rawId != static_cast<double>(static_cast<qint64>(rawId)))
        return Result<UpdateSource>::failure(validationError("package.invalidUpdateSource"));
    return Result<UpdateSource>::success({repository.toLower(), static_cast<qint64>(rawId)});
}
bool validPackageId(const QString& value)
{
    static const QRegularExpression id(QStringLiteral("\\A[A-Za-z][A-Za-z0-9_-]*(?:\\.[A-Za-z0-9_-]+)*\\z"));
    return value.size() <= 128 && id.match(value).hasMatch();
}
bool validPackageVersion(const QString& value)
{
    static const QRegularExpression version(QStringLiteral("\\A(?:0|[1-9][0-9]*)(?:\\.(?:0|[1-9][0-9]*)){2}\\z"));
    return value.size() <= 64 && version.match(value).hasMatch();
}
bool validLanguageLocale(const QString& value)
{
    static const QRegularExpression locale(QStringLiteral("\\A[a-z]{2,3}(?:-[a-z0-9]{2,8}){0,4}\\z"));
    return locale.match(value).hasMatch() && value != "en";
}

Result<QJsonObject> readLocalizationSnapshot(const QByteArray& bytes, bool languagePack, bool checkTargetArguments)
{
    using Output = Result<QJsonObject>;
    if (bytes.size() > maxLanguageBytes)
        return Output::failure(validationError("package.aLanguagePackMustBeUTF8"));
    const auto snapshot = objectFromUtf8(bytes);
    const auto defaults = languagePack ? QJsonObject{} : snapshot.value("en").toObject();
    if (snapshot.isEmpty() || snapshot.size() > maxLocalizationFiles || (!languagePack && defaults.isEmpty()))
        return Output::failure(invalidLocalizations());
    int remainingMessages = maxMessageEntries;
    for (auto bundle = snapshot.constBegin(); bundle != snapshot.constEnd(); ++bundle) {
        const auto& owner = bundle.key();
        const auto messages = bundle.value().toObject();
        const bool validOwner = languagePack ? validPackageId(owner) : owner == "en" || validLanguageLocale(owner);
        if (!validOwner || messages.isEmpty() || messages.size() > remainingMessages)
            return Output::failure(invalidLocalizations());
        remainingMessages -= messages.size();
        const auto source = languagePack && checkTargetArguments ? plugin_runtime::detail::defaultMessagesForTarget(owner) : defaults;
        for (auto entry = messages.constBegin(); entry != messages.constEnd(); ++entry) {
            const auto text = entry.value().toString();
            if (entry.key().isEmpty() || text.isEmpty() || entry.key().contains(QChar::Null) || text.contains(QChar::Null))
                return Output::failure(validationError("package.languagePackEntriesRequireASourceAnd"));
            // Installed language packs may outlive a version of the target's default catalog.
            // Their resolved strings are checked against current defaults per message.
            if (languagePack ? !checkTargetArguments : owner == "en") continue;
            const auto english = source.value(entry.key()).toString();
            if (!languagePack && english.isEmpty()) return Output::failure(invalidLocalizations());
            if (!english.isEmpty() && !plugin_runtime::detail::matchingMessageArguments(english, text))
                return Output::failure(validationError("package.translationArgumentsDiffer", entry.key()));
        }
    }
    return Output::success(snapshot);
}
bool validIcon(const QByteArray& data)
{
    if (data.size() < 33 || data.size() > maxIcon || !data.startsWith("\x89PNG\r\n\x1a\n") ||
        data.mid(12, 4) != "IHDR") return false;
    const auto width = qFromBigEndian<quint32>(data.constData() + 16);
    const auto height = qFromBigEndian<quint32>(data.constData() + 20);
    return width && height && width <= 512 && height <= 512;
}
static Result<QString> decodeText(const QByteArray& bytes, const QString& name)
{
    if (bytes.size() > maxMarkdown)
        return Result<QString>::failure(validationError("package.documentTooLarge", name));
    const auto utf8 = bytes.startsWith("\xef\xbb\xbf") ? bytes.mid(3) : bytes;
    const auto text = QString::fromUtf8(utf8.constData(), utf8.size());
    if (text.trimmed().isEmpty() || text.toUtf8() != utf8)
        return Result<QString>::failure(validationError("package.documentNotUtf8", name));
    for (const auto ch : text) {
        if (ch.category() == QChar::Other_Control && ch != '\t' && ch != '\r' && ch != '\n')
            return Result<QString>::failure(validationError("package.unexpectedControlCharacterIn", name));
    }
    return Result<QString>::success(text);
}
Result<QString> decodeMarkdown(const QByteArray& bytes, const MarkdownMember& member)
{
    return decodeText(bytes, QString::fromLatin1(member.filename));
}
Result<void> readPresentation(const QJsonObject& json, Package& p)
{
    p.kind = json.value("kind").toString();
    if (json.value("formatVersion") != QJsonValue(p.kind == "language" ? 1 : 2))
        return Result<void>::failure(validationError("package.unsupportedPackageJsonFormatVersion"));
    p.name = json.value("name").toString();
    p.publisher = json.value("publisher").toString();
    p.description = json.value("description").toString();
    if ((p.kind != "business" && p.kind != "desktop" && p.kind != "desktop-layout" && p.kind != "language" && p.kind != "service") ||
        !validText(p.name, 128) ||
        !validText(p.publisher, 128) || (json.contains("description") &&
        (!json.value("description").isString() || (!p.description.isEmpty() && !validText(p.description, 2048)))) ||
        (json.contains("defaultConfig") && !json.value("defaultConfig").isObject()))
        return Result<void>::failure(validationError("package.invalidExtensionTypeDisplayMetadataOrDefault"));
    p.defaultConfig = QString::fromUtf8(QJsonDocument(json.value("defaultConfig").toObject()).toJson(QJsonDocument::Compact));
    return readResources(json, p);
}

Result<Package> unpack(const QString& path, const QString& destination, bool bundled, QJsonObject* english)
{
    using ResultType = Result<Package>;
    QFile file(path);
    if (!path.endsWith(".pluginpkg", Qt::CaseInsensitive) || !file.open(QIODevice::ReadOnly) ||
        file.size() < 1 || file.size() > maxPackage)
        return ResultType::failure(validationError("package.cannotReadPackageOrSizeExceedsThe"));
    const auto bytes = file.read(maxPackage + 1);
    if (bytes.size() != file.size() || bytes.size() > maxPackage || file.error() != QFileDevice::NoError)
        return ResultType::failure(validationError("package.packageChangedOrCouldNotBeRead"));
    Archive archive(bytes);
    const auto indexed = archive.index();
    if (!indexed.hasValue()) return ResultType::failure(indexed.error());
    const auto descriptor = archive.read("package.json", maxManifest);
    if (!descriptor.hasValue()) return ResultType::failure(descriptor.error());
    Package p;
    const auto metadata = QJsonDocument::fromJson(descriptor.value()).object();
    const auto presentation = readPresentation(metadata, p);
    if (!presentation.hasValue()) return ResultType::failure(presentation.error());
    p.packageHash = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
    p.packageBytes = bytes.size();
    const bool language = p.kind == "language";
    QByteArray library, manifest;
    if (language) {
        p.moduleId = metadata.value("moduleId").toString();
        p.version = metadata.value("version").toString();
        p.locale = metadata.value("locale").toString();
        if (!validPackageId(p.moduleId) || !validPackageVersion(p.version) || !validLanguageLocale(p.locale) ||
            metadata.contains("pluginId"))
            return ResultType::failure(invalidLocalizations());
    } else {
        const auto payload = archive.read("module.json", maxManifest);
        if (!payload.hasValue()) return ResultType::failure(payload.error());
        manifest = payload.value();
        const auto parsed = module::parseManifest(manifest.toStdString());
        if (!parsed.hasValue()) return ResultType::failure(parsed.error());
        const auto& module = parsed.value();
        if (module.loader != module::ModuleLoader::QtUi || module.unloadPolicy != module::ModuleUnloadPolicy::Resident ||
            module.plugins.size() != 1)
            return ResultType::failure(validationError("package.anPluginRuntimePackageRequiresOneResidentQt"));
        p.pluginId = QString::fromStdString(module.plugins.front());
        p.moduleId = QString::fromStdString(module.moduleId);
        for (const auto& required : p.companions)
            if (bundled || required.moduleId.compare(p.moduleId, Qt::CaseInsensitive) == 0)
                return ResultType::failure(validationError("package.invalidCompanion"));
        p.version = QString::fromStdString(module.moduleVersion);
        p.sha256 = QString::fromStdString(module.sha256);
        library = QByteArray::fromStdString(module.library);
        if (!archive.entries.contains(library))
            return ResultType::failure(validationError("package.packageContentsDifferFromTheDeclaredPayload"));
    }
    if (!bundled && isReservedIdentity(p.moduleId, p.pluginId))
        return ResultType::failure(validationError("package.thisIdentityBelongsToThePlatform"));
    const bool hasIcon = archive.entries.contains("icon.png");
    const bool hasMessages = archive.entries.contains("messages.en.json");
    const bool hasLicense = archive.entries.contains("LICENSE.txt");
    int expectedMembers = (language ? 1 : 3) + int(hasIcon) + int(hasMessages) + int(hasLicense);
    if ((bundled && (language || !hasMessages)) || (hasMessages && (language || metadata.contains("localizations"))))
        return ResultType::failure(invalidLocalizations());
    auto parsedLocalizations = unpackLocalizations(archive, metadata, language, expectedMembers);
    if (!parsedLocalizations.hasValue()) return ResultType::failure(parsedLocalizations.error());
    auto localizations = std::move(parsedLocalizations).value();
    for (const auto& member : markdownMembers) {
        if (!archive.entries.contains(member.filename)) continue;
        ++expectedMembers;
        auto bytesRead = archive.read(member.filename, maxMarkdown);
        if (!bytesRead.hasValue()) return ResultType::failure(bytesRead.error());
        auto text = decodeMarkdown(bytesRead.value(), member);
        if (!text.hasValue()) return ResultType::failure(text.error());
        p.*member.text = std::move(text).value();
    }
    if (hasLicense) {
        const auto license = archive.read("LICENSE.txt", maxMarkdown);
        if (!license.hasValue()) return ResultType::failure(license.error());
        const auto text = decodeText(license.value(), QStringLiteral("LICENSE.txt"));
        if (!text.hasValue()) return ResultType::failure(text.error());
    }
    if (archive.entries.size() != expectedMembers)
        return ResultType::failure(validationError("package.packageContentsDifferFromTheDeclaredPayload"));
    if (hasIcon) {
        auto icon = archive.read("icon.png", maxIcon);
        if (!icon.hasValue()) return ResultType::failure(icon.error());
        if (!validIcon(icon.value())) return ResultType::failure(validationError("package.expectedAPNGIconNoLargerThan"));
        p.icon = std::move(icon).value();
    }
    QByteArray englishMessages;
    if (hasMessages) {
        const auto messages = archive.read("messages.en.json", maxLanguageBytes);
        if (!messages.hasValue()) return ResultType::failure(messages.error());
        p.defaultMessages = objectFromUtf8(messages.value());
        const auto snapshot = QJsonDocument(QJsonObject{{"en", p.defaultMessages}}).toJson(QJsonDocument::Compact);
        const auto verified = readLocalizationSnapshot(snapshot, false);
        if (!verified.hasValue()) return ResultType::failure(verified.error());
        if (!bundled) localizations = snapshot;
        englishMessages = messages.value();
    }
    if (!localizations.isEmpty()) {
        auto digest = QString::fromLatin1(QCryptographicHash::hash(localizations, QCryptographicHash::Sha256).toHex());
        (language ? p.sha256 : p.localizationHash) = std::move(digest);
        if (!language && p.defaultMessages.isEmpty())
            p.defaultMessages = QJsonDocument::fromJson(localizations).object().value("en").toObject();
    }
    if (english) *english = p.defaultMessages;
    if (bundled && destination.isEmpty()) {
        // The loader preflights the installed DLL against this digest before mapping it.
        const auto verified = archive.verifyLibrary(library, p.sha256);
        if (!verified.hasValue()) return ResultType::failure(verified.error());
        return ResultType::success(std::move(p));
    }
    const QDir dir(destination);
    if (bundled && !stageFile(dir, QStringLiteral("messages.en.json"), englishMessages))
        return ResultType::failure(validationError("package.cannotStageLocalization", ErrorCode::ConfigIo));
    if (!localizations.isEmpty() && !stageFile(dir, QLatin1String(localizationSnapshotFile), localizations))
        return ResultType::failure(validationError("package.cannotStageLocalization", ErrorCode::ConfigIo));
    if (language) return ResultType::success(std::move(p));
    if (!stageFile(dir, QStringLiteral("module.json"), manifest))
        return ResultType::failure(validationError("package.cannotStageModuleJson", ErrorCode::ConfigIo));
    QFile dll(dir.filePath(QString::fromUtf8(library)));
    const auto extraction = archive.writeLibrary(library, dll);
    if (!extraction.hasValue()) return ResultType::failure(extraction.error());
    const auto inspected = module::inspectQtModule(destination.toStdString(), "module.json");
    if (!inspected.hasValue()) return ResultType::failure(inspected.error());
    return ResultType::success(std::move(p));
}
}

namespace plugin_runtime::extensions {
QString Catalog::defaultRoot()
{
    const auto base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return base.isEmpty() ? QString{} : QDir(base).filePath("extensions");
}

bool isReservedIdentity(const QString& moduleId, const QString& pluginId, ExtensionSource source)
{
    if (moduleId.compare(QLatin1String(workbench::startupModuleId), Qt::CaseInsensitive) == 0 ||
        moduleId.compare(QLatin1String(plugin_runtime::detail::packageMessageTarget), Qt::CaseInsensitive) == 0) return true;
    if (source == ExtensionSource::InstalledPackage &&
        (moduleId.compare(QStringLiteral("builtin"), Qt::CaseInsensitive) == 0 ||
         moduleId.compare(QStringLiteral("extension"), Qt::CaseInsensitive) == 0)) return true;
    return pluginId.startsWith(QStringLiteral("host."), Qt::CaseInsensitive);
}

Result<Package> Catalog::preview(const QString& file)
{
    QTemporaryDir dir;
    if (!dir.isValid())
        return Result<Package>::failure(detail::validationError("package.cannotCreateAPrivatePackageStagingDirectory", ErrorCode::ConfigIo));
    return detail::unpack(file, dir.path());
}
Result<Package> Catalog::previewBundled(const QString& file)
{
    return detail::unpack(file, {}, true);
}
}
