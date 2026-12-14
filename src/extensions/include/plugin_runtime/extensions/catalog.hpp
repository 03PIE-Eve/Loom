/** @file catalog.hpp
 * @brief 用户级扩展内容及其下次装配选择。只发布文件和元数据，启动实例由工作台协调。
 */
#pragma once
#include <plugin_runtime/result.hpp>
#include <QByteArray>
#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <optional>
#include <vector>

namespace plugin_runtime::extensions {
enum class ExtensionSource { InstalledPackage, DevelopmentManifest };
/** Identities reserved by the runtime itself. Product roles are checked by the owning profile. */
bool isReservedIdentity(const QString& moduleId, const QString& pluginId,
                        ExtensionSource source = ExtensionSource::InstalledPackage);

struct UpdateSource {
    QString repository;
    qint64 repositoryId = 0;

    bool operator==(const UpdateSource& other) const
    {
        return repositoryId == other.repositoryId && repository.compare(other.repository, Qt::CaseInsensitive) == 0;
    }
    bool operator!=(const UpdateSource& other) const { return !(*this == other); }
};

struct PackageCompanion {
    QString moduleId, repository;
    qint64 repositoryId = 0;
    QString minVersion, maxVersion;
    bool optional = false;
};

struct Package {
    QString moduleId, pluginId, version, name, publisher, description, kind;
    QString sha256, packageHash, defaultConfig, manifestPath;
    QByteArray icon;
    QString readme;
    QStringList categories;
    QString homepage, repository, issues, license;
    qint64 packageBytes = -1;
    QDateTime installedAt; // UTC time when this archive was selected in the local catalog.
    QString changelog;
    QString locale, resourcePath, localizationHash;
    QJsonObject defaultMessages;
    std::optional<UpdateSource> updateSource;
    std::optional<UpdateSource> downloadedFrom;
    QString workbenchVersion, workbenchContract;
    std::vector<PackageCompanion> companions;
};

struct Language {
    QString locale = QStringLiteral("en");
    QString moduleId, sha256;
    QJsonObject messages;
};

struct LanguageSelection {
    QString moduleId;
    bool resourceValid = false;
};

class Catalog {
public:
    static QString defaultRoot();
    explicit Catalog(QString root = defaultRoot());
    /** 只读预检。Qt 插件 metadata 由应用线程检查，预览不执行工厂代码。 */
    static Result<Package> preview(const QString& file);
    /** Inspect a package from the product's own installation directory. */
    static Result<Package> previewBundled(const QString& file);
    /** Return installed packages and optionally the language requested in the same catalog snapshot. */
    Result<QVector<Package>> installed(LanguageSelection* requestedLanguage = nullptr) const;
    /** 仅接受与用户确认时完全一致的包字节。返回不可覆盖的模块清单路径。 */
    Result<Package> install(const QString& file, const QString& expectedPackageHash, const QString& expectedModuleId = {},
                            std::optional<QString> expectedInstalledHash = std::nullopt,
                            std::optional<UpdateSource> downloadedFrom = std::nullopt,
                            std::optional<QString> verifiedLegacyHash = std::nullopt);
    Result<void> installDefault(const QString& file, const QString& sha256);
    Result<void> remove(const QString& moduleId, const QString& expectedPackageHash);
    Result<Language> selectedLanguage() const;
    /** Read the package's verified localization snapshot by content digest. */
    Result<QJsonObject> localizations(const Package& package) const;
    Result<void> selectLanguage(const QString& moduleId, const QString& expectedPackageHash, bool enable);
private:
    Result<Package> installPackage(const QString& file, const QString& expectedPackageHash,
                                   const QString& expectedModuleId, std::optional<QString> expectedInstalledHash,
                                   std::optional<UpdateSource> downloadedFrom, std::optional<QString> verifiedLegacyHash, bool seed);
    QString root_;
};
}
