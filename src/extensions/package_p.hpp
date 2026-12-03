#pragma once
#include <plugin_runtime/extensions/catalog.hpp>
#include <QJsonObject>

namespace plugin_runtime::extensions::detail {
ErrorInfo packageError(const QString& message, ErrorCode code = ErrorCode::ConfigInvalid);
ErrorInfo validationError(const char* id, ErrorCode code = ErrorCode::ConfigInvalid);
inline constexpr int maxLanguageBytes = 512 * 1024;
inline constexpr char localizationSnapshotFile[] = "localizations.json";
Result<Package> unpack(const QString& file, const QString& dir, bool bundled = false, QJsonObject* english = nullptr);
Result<void> readPresentation(const QJsonObject& json, Package& package);
Result<UpdateSource> readUpdateSource(const QJsonValue& value);
bool validPackageId(const QString& id);
bool validPackageVersion(const QString& version);
bool validLanguageLocale(const QString& locale);
Result<QJsonObject> readLocalizationSnapshot(const QByteArray& bytes, bool languagePack,
                                             bool checkTargetArguments = false);
struct MarkdownMember {
    const char* filename;
    const char* catalogKey;
    QString Package::*text;
};
inline constexpr MarkdownMember markdownMembers[]{
    {"README.md", "readme", &Package::readme},
    {"CHANGELOG.md", "changelog", &Package::changelog}
};
Result<QString> decodeMarkdown(const QByteArray& bytes, const MarkdownMember& member);
bool validIcon(const QByteArray& bytes);
bool reclaimArtifact(const QString& store, const QString& sha256);
bool preserveDamagedArtifact(const QString& store, const QString& sha256, const QString& library);
}
