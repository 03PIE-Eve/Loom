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
#include <QMap>
#include <optional>
#include <vector>
#include <functional>
#include <QVersionNumber>

namespace plugin_runtime::extensions {
enum class ExtensionSource { InstalledPackage, DevelopmentManifest };
/** @brief 校验运行时保留身份；产品角色由宿主另行校验。 */
bool isReservedIdentity(const QString& moduleId, const QString& pluginId,
                        ExtensionSource source = ExtensionSource::InstalledPackage);

/** @brief 发布源的地址和 GitHub 数字身份。 */
struct UpdateSource {
    QString repository;
    qint64 repositoryId = 0;

    /** @brief 比较仓库数字身份及忽略大小写的地址。 */
    bool operator==(const UpdateSource& other) const
    {
        return repositoryId == other.repositoryId && repository.compare(other.repository, Qt::CaseInsensitive) == 0;
    }
    /** @brief 判断源是否不同。 */
    bool operator!=(const UpdateSource& other) const { return !(*this == other); }
};

/** @brief 配套包的来源、版本区间及可选性。 */
struct PackageCompanion {
    QString moduleId, repository;
    qint64 repositoryId = 0;
    QString minVersion, maxVersion;
    bool optional = false;
};

/** @brief 已审阅制品和安装时取得的本地属性。 */
struct Package {
    QString moduleId, pluginId, version, name, publisher, description, kind;
    QString sha256, packageHash, defaultConfig, manifestPath;
    QByteArray icon;
    QString readme;
    QStringList categories;
    QString homepage, repository, issues, license;
    qint64 packageBytes = -1;
    QDateTime installedAt; // 本地目录选中此包的 UTC 时间。
    QString changelog;
    QString locale, resourcePath, localizationHash;
    QJsonObject defaultMessages;
    std::optional<UpdateSource> updateSource;
    std::optional<UpdateSource> downloadedFrom;
    QString workbenchVersion, workbenchContract;
    std::vector<PackageCompanion> companions;
    /** @brief 缺省只允许重启生效。双边显式准入才允许空闲时换版。 */
    QString lifecycle = QStringLiteral("restartOnly");
    bool stateTransfer = false;
};

/** @brief 已校验的语言资源快照。 */
struct Language {
    QString locale = QStringLiteral("en");
    QString moduleId, sha256;
    QJsonObject messages;
};

/** @brief 目录中的语言选择及对应资源的可用性。 */
struct LanguageSelection {
    QString moduleId;
    bool resourceValid = false;
};

/** @brief 用户审阅过的单个归档及确认时的目录版本。 */
struct ReviewedPackage {
    QString file, archiveHash, moduleId;
    std::optional<QString> installedHash;
    std::optional<UpdateSource> downloadedFrom;
    std::optional<QString> verifiedLegacyHash;
    bool reuse = false;
};

/** @brief 宿主持有锁和暂存内容。先绑定需要保存的工作区目标，再在保存成功后提交一次。 */
struct PreparedInstall {
    QVector<Package> packages;
    /** @brief 绑定新目标和会话已接受的回滚目标。不会回写原目标的事务传入空的第二项。 */
    std::function<Result<void>(const std::string&, const std::string&)> bindWorkspace;
    std::function<Result<void>()> commit;
    std::function<Result<void>()> abort;
    std::function<void()> retainForRecovery;
};

/** @brief 配套包必须满足来源、种类、无嵌套及半开版本区间约束。 */
inline bool matchesCompanion(const PackageCompanion& companion, const Package& package)
{
    const auto version = QVersionNumber::fromString(package.version);
    return package.moduleId == companion.moduleId && package.companions.empty() &&
        (package.kind == "business" || package.kind == "service") &&
        package.updateSource == UpdateSource{companion.repository, companion.repositoryId} &&
        version.toString() == package.version && version >= QVersionNumber::fromString(companion.minVersion) &&
        version < QVersionNumber::fromString(companion.maxVersion);
}

/** @brief 仅供受信任的扩展管理器使用。目录根、恢复和回收由宿主掌握。 */
class ICatalog {
public:
    /** @brief 管理器退出只释放其借用的服务引用。 */
    virtual ~ICatalog() = default;
    /** @brief 无副作用读取同一索引中的已装包和语言选择。 */
    virtual Result<QVector<Package>> installed(LanguageSelection* requestedLanguage = nullptr) const = 0;
    /** @brief 校验归档摘要与现有记录后发布单个包。 */
    virtual Result<Package> install(const QString& file, const QString& expectedPackageHash, const QString& expectedModuleId = {},
                                    std::optional<QString> expectedInstalledHash = std::nullopt,
                                    std::optional<UpdateSource> downloadedFrom = std::nullopt,
                                    std::optional<QString> verifiedLegacyHash = std::nullopt) = 0;
    /** @brief 初装默认包，保留用户曾经卸载的意图。 */
    virtual Result<void> installDefault(const QString& file, const QString& sha256) = 0;
    /** @brief 暂存根包与已确认的配套选择，等待工作区接受目标。 */
    virtual Result<PreparedInstall> prepareLinkedInstall(const std::vector<ReviewedPackage>& selected) = 0;
    /** @brief 锁内复核后执行已确认的清理并移除记录。普通移除不提供清理回调。 */
    virtual Result<void> removeInstallation(const QString& moduleId, const QString& expectedPackageHash,
                                             const std::function<Result<void>()>& deleteData) = 0;
    /** @brief 移除包选择，保留用户数据。 */
    Result<void> remove(const QString& id, const QString& hash) { return removeInstallation(id, hash, {}); }
    /** @brief 返回已选中且仍有效的语言。 */
    virtual Result<Language> selectedLanguage() const = 0;
    /** @brief 按摘要读取本地化快照。 */
    virtual Result<QJsonObject> localizations(const Package& package) const = 0;
    /** @brief 选择或停用指定摘要的语言包。 */
    virtual Result<void> selectLanguage(const QString& moduleId, const QString& expectedPackageHash, bool enable) = 0;
};

/** @brief 同一安装事务内保存的来源证明。无批次表示独立装入，缺记录表示未知。 */
struct InstallOrigin {
    QString packageHash, root, batch, workspace;
};

/** @brief 目录锁内的实际选择及来源。当前工作区用路径摘要标识。 */
struct InstallLedger {
    QMap<QString, InstallOrigin> records;
    QString workspace, indexHash;
};

/** @brief 仅宿主查询安装来源并在用户单独接管时退出组合管理。 */
class InstallationOwnership {
public:
    /** @brief 目录拥有回执，与工作区的管理器代次无关。 */
    virtual ~InstallationOwnership() = default;
    /** @brief 只读取得当前已提交选择的回执。 */
    virtual Result<InstallLedger> origins() const = 0;
    /** @brief 显式启用已由套件装入的单项后，套件不再拥有该项。 */
    virtual Result<void> takeOwnership(const QString& moduleId, const QString& expectedHash) = 0;
};

/** @brief 工作区宿主的目录实现。仅宿主和独立测试程序链接实现库。 */
class Catalog final : public ICatalog, public InstallationOwnership {
public:
    /** @brief 当前发行版用户目录下的扩展存储根。 */
    static QString defaultRoot();
    /** @brief 固定目录。构造不触发目录扫描、恢复或回收。 */
    explicit Catalog(QString root = defaultRoot());
    /** @brief 同一索引中取得实际包身份和配套归属。 */
    Result<InstallLedger> origins() const override;
    /** @brief 锁内核验被显式启用的安装，取消其组合写权限。 */
    Result<void> takeOwnership(const QString& moduleId, const QString& expectedHash) override;
    /** @brief 在默认包安装、工作区会话装配和回收前调用。路径由宿主提供。 */
    Result<void> recover(const QString& workspaceFile = {});
    /** @brief 显式重试以往未能安全删除的制品，未决事务期间拒绝执行。 */
    Result<void> collectRetired();
    /** @brief 只读预检，Qt 元数据由应用线程检查，预览不执行工厂。 */
    static Result<Package> preview(const QString& file);
    /** @brief 检查来自产品安装目录的预装包。 */
    static Result<Package> previewBundled(const QString& file);
    Result<QVector<Package>> installed(LanguageSelection* requestedLanguage = nullptr) const override;
    Result<Package> install(const QString& file, const QString& expectedPackageHash, const QString& expectedModuleId = {},
                            std::optional<QString> expectedInstalledHash = std::nullopt,
                            std::optional<UpdateSource> downloadedFrom = std::nullopt,
                            std::optional<QString> verifiedLegacyHash = std::nullopt) override;
    Result<void> installDefault(const QString& file, const QString& sha256) override;
    Result<PreparedInstall> prepareLinkedInstall(const std::vector<ReviewedPackage>& selected) override;
    Result<void> removeInstallation(const QString& moduleId, const QString& expectedPackageHash,
                                    const std::function<Result<void>()>& deleteData) override;
    Result<Language> selectedLanguage() const override;
    Result<QJsonObject> localizations(const Package& package) const override;
    Result<void> selectLanguage(const QString& moduleId, const QString& expectedPackageHash, bool enable) override;
private:
    /** @brief 单包与默认包共用暂存及提交过程。 */
    Result<Package> installPackage(const QString& file, const QString& expectedPackageHash,
                                   const QString& expectedModuleId, std::optional<QString> expectedInstalledHash,
                                   std::optional<UpdateSource> downloadedFrom, std::optional<QString> verifiedLegacyHash, bool seed);
    QString root_, workspaceFile_;
};
}
