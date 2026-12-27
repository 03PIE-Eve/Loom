/** @file catalog.cpp
 * @brief 由宿主统一发布用户扩展索引，运行实例由工作区另行管理。
 */
#include "package_p.hpp"
#include "journal.hpp"
#include <plugin_runtime/loader/qt_file.hpp>
#include "desktop_text.hpp"
#include <plugin_runtime/module/install.hpp>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QUuid>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryDir>
#include <algorithm>
#include <memory>
#include <utility>

namespace plugin_runtime::extensions {
namespace {
using detail::maxIndexBytes;
constexpr int writerWaitMs = 1000;
const QString indexName = QStringLiteral("extensions.json");
/** @brief 安装选择、发布指纹及已持久化的回收队列。 */
struct Index {
    QMap<QString, Package> current;
    QMap<QString, InstallOrigin> origins;
    QString indexHash;
    // 同一模块版本的已发布内容不可变，卸载后继续保留指纹。
    QJsonObject releases;
    QSet<QString> retired;
    QSet<QString> retiredLocalizations;
    QString selectedLanguage;
};

/** @brief 取语言包或原生包中本地化资源的内容身份。 */
const QString& localizationDigest(const Package& package)
{
    return package.kind == "language" ? package.sha256 : package.localizationHash;
}

/** @brief 以资源摘要定位快照。 */
QString localizationPath(const QDir& root, const QString& sha256)
{
    return root.filePath("languages/" + sha256 + ".json");
}

/** @brief 拒绝跨目录链接。 */
bool redirected(const QFileInfo& info) { return info.isSymLink() || info.isJunction(); }

/** @brief 为目录错误设置独立的诊断阶段。 */
ErrorInfo indexError(const QString& message, ErrorCode code = ErrorCode::ConfigInvalid)
{
    auto result = makeError(code, message.toStdString());
    result.phase = "extensions.catalog";
    return result;
}

enum class ReleaseFields { Current, BeforeResources };

/** @brief 保存已验证的仓库身份。 */
QJsonObject serialize(const UpdateSource& source)
{
    return {{"repository", source.repository}, {"repositoryId", static_cast<double>(source.repositoryId)}};
}

/** @brief 按指定格式生成与本地安装时间无关的记录。 */
QJsonObject serialize(const Package& p, ReleaseFields fields = ReleaseFields::Current)
{
    QJsonObject json{{"formatVersion", p.kind == "language" ? 1 : 2}, {"kind", p.kind}, {"name", p.name}, {"publisher", p.publisher},
        {"description", p.description}, {"defaultConfig", QJsonDocument::fromJson(p.defaultConfig.toUtf8()).object()},
        {"moduleId", p.moduleId}, {"pluginId", p.pluginId}, {"version", p.version}, {"sha256", p.sha256},
        {"packageHash", p.packageHash}, {"icon", QString::fromLatin1(p.icon.toBase64())}};
    if (!p.locale.isEmpty()) json.insert("locale", p.locale);
    if (!p.localizationHash.isEmpty()) json.insert("localizationHash", p.localizationHash);
    // 忽略缺失的属性，保留既有版本的指纹。
    for (const auto& member : detail::markdownMembers)
        if (!(p.*member.text).isEmpty()) json.insert(member.catalogKey, p.*member.text);
    if (fields == ReleaseFields::BeforeResources) return json;
    if (!p.categories.isEmpty()) json.insert("categories", QJsonArray::fromStringList(p.categories));
    if (!p.homepage.isEmpty()) json.insert("homepage", p.homepage);
    if (!p.repository.isEmpty()) json.insert("repository", p.repository);
    if (!p.issues.isEmpty()) json.insert("bugs", p.issues);
    if (!p.license.isEmpty()) json.insert("license", p.license);
    if (p.updateSource) json.insert("updateSource", serialize(*p.updateSource));
    if (!p.companions.empty()) {
        QJsonArray companions;
        for (const auto& link : p.companions) {
            companions.append(QJsonObject{{"moduleId", link.moduleId}, {"repository", link.repository},
                {"repositoryId", static_cast<double>(link.repositoryId)}, {"minVersion", link.minVersion},
                {"maxVersion", link.maxVersion}, {"optional", link.optional}});
        }
        json.insert("companions", companions);
    }
    if (p.lifecycle != QLatin1String("restartOnly")) json.insert("lifecycle", p.lifecycle);
    if (p.stateTransfer) json.insert("stateTransfer", true);
    if (!p.workbenchVersion.isEmpty())
        json.insert("workbench", QJsonObject{{"version", p.workbenchVersion}, {"contract", p.workbenchContract}});
    return json;
}

/** @brief 按稳定字段计算同版本不可变内容的指纹。 */
QString fingerprint(const Package& p, ReleaseFields fields = ReleaseFields::Current)
{
    auto json = serialize(p, fields);
    json.insert("formatVersion", 1); // 归档格式升级不改变目录指纹。
    json.remove("packageHash"); // ZIP 时间戳变化不改变版本身份。
    return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(json).toJson(QJsonDocument::Compact),
                                                       QCryptographicHash::Sha256).toHex());
}

/** @brief 生成发布记录的唯一键。 */
QString releaseKey(const Package& p) { return p.moduleId + '/' + p.version; }
/** @brief 检查规范的小写 SHA-256。 */
bool digest(const QString& value)
{
    static const QRegularExpression pattern(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    return pattern.match(value).hasMatch();
}

/** @brief 按受限元数据重新构建包位置和来源。 */
Result<Package> deserialize(const QJsonObject& object, const QDir& root)
{
    Package p;
    // 已安装的旧契约记录仍可以读取和移除，但装配时须另行通过契约检查。
    auto presentation = object;
    if (presentation.value("kind") != "language" && presentation.value("formatVersion") == QJsonValue(1))
        presentation.insert("formatVersion", 2);
    const auto read = detail::readPresentation(presentation, p);
    if (!read.hasValue()) return Result<Package>::failure(read.error());
    if (object.contains("downloadedFrom")) {
        auto source = detail::readUpdateSource(object.value("downloadedFrom"));
        if (!source.hasValue()) return Result<Package>::failure(source.error());
        p.downloadedFrom = std::move(source).value();
    }
    for (const auto& member : detail::markdownMembers) {
        if (!object.contains(member.catalogKey)) continue;
        const auto text = detail::decodeMarkdown(object.value(member.catalogKey).toString().toUtf8(), member);
        if (!text.hasValue()) return Result<Package>::failure(text.error());
        p.*member.text = text.value();
    }
    p.moduleId = object.value("moduleId").toString();
    p.pluginId = object.value("pluginId").toString();
    p.version = object.value("version").toString();
    p.packageHash = object.value("packageHash").toString();
    p.sha256 = object.value("sha256").toString();
    p.locale = object.value("locale").toString();
    p.localizationHash = object.value("localizationHash").toString();
    const bool language = p.kind == "language";
    if (!digest(p.sha256) || !digest(p.packageHash) || !detail::validPackageId(p.moduleId) ||
        !detail::validPackageVersion(p.version) ||
        (object.contains("localizationHash") && (language || !digest(p.localizationHash))) ||
        isReservedIdentity(p.moduleId, p.pluginId) ||
        (language ? !p.pluginId.isEmpty() || !detail::validLanguageLocale(p.locale)
                  : !detail::validPackageId(p.pluginId) || !p.locale.isEmpty()))
        return Result<Package>::failure(indexError(workspaceText("extensions.invalidExtensionIdentityInTheCatalog")));
    const auto encoded = object.value("icon").toString().toLatin1();
    if (!encoded.isEmpty()) {
        p.icon = QByteArray::fromBase64(encoded);
        if (!detail::validIcon(p.icon) || p.icon.toBase64() != encoded)
            return Result<Package>::failure(indexError(workspaceText("extensions.invalidIconInTheExtensionCatalog")));
    }
    if (object.contains("packageBytes")) {
        p.packageBytes = object.value("packageBytes").toInt(-1);
        if (p.packageBytes <= 0)
            return Result<Package>::failure(indexError(workspaceText("extensions.invalidArchiveSizeInTheExtensionCatalog")));
    }
    if (object.contains("installedAt")) {
        p.installedAt = QDateTime::fromString(object.value("installedAt").toString(), Qt::ISODateWithMs);
        if (!p.installedAt.isValid() || p.installedAt.timeSpec() != Qt::UTC)
            return Result<Package>::failure(indexError(workspaceText("extensions.invalidUTCInstallationTimeInTheExtension")));
    }
    // 只根据已校验的摘要定位文件，不使用目录 JSON 中的路径。
    if (!localizationDigest(p).isEmpty()) p.resourcePath = localizationPath(root, localizationDigest(p));
    if (!language)
        p.manifestPath = root.filePath("artifacts/" + p.sha256 + "/module.json");
    return Result<Package>::success(std::move(p));
}

/** @brief 只读解析目录，拒绝不一致的发布指纹、重复身份与回收冲突。 */
Result<Index> load(const QDir& root)
{
    using Output = Result<Index>;
    if (!root.isAbsolute()) return Output::failure(indexError(workspaceText("extensions.anAbsoluteExtensionDirectoryIsRequired")));
    QFile file(root.filePath(indexName));
    if (!file.exists()) return Output::success({});
    if (!file.open(QIODevice::ReadOnly)) return Output::failure(indexError(file.errorString(), ErrorCode::ConfigIo));
    const auto bytes = file.read(maxIndexBytes + 1);
    if (bytes.size() > maxIndexBytes || file.error() != QFileDevice::NoError)
        return Output::failure(indexError(workspaceText("extensions.couldNotReadExtensionCatalogWithinIts")));
    const auto json = QJsonDocument::fromJson(bytes).object();
    if (json.value("formatVersion") != QJsonValue(1) || !json.value("extensions").isArray() ||
        !json.value("releases").isObject()) return Output::failure(indexError(workspaceText("extensions.invalidExtensionCatalog")));
    Index index;
    index.releases = json.value("releases").toObject();
    index.indexHash = detail::sha256(bytes);
    const std::pair<const char*, QSet<QString>*> queues[]{
        {"retired", &index.retired}, {"retiredLanguages", &index.retiredLocalizations}};
    for (const auto& entry : queues) {
        if (json.contains(entry.first) && !json.value(entry.first).isArray())
            return Output::failure(indexError(workspaceText("extensions.invalidRetiredArtifactList")));
        for (const auto item : json.value(entry.first).toArray()) {
            const auto hash = item.toString();
            if (!digest(hash)) return Output::failure(indexError(workspaceText("extensions.invalidRetiredArtifactDigest")));
            entry.second->insert(hash);
        }
    }
    QSet<QString> plugins, locales;
    for (const auto entry : json.value("extensions").toArray()) {
        auto parsed = deserialize(entry.toObject(), root);
        if (!parsed.hasValue()) return Output::failure(parsed.error());
        auto p = std::move(parsed).value();
        const bool language = p.kind == "language";
        if (index.current.contains(p.moduleId) ||
            (language ? locales.contains(p.locale) : plugins.contains(p.pluginId) || index.retired.contains(p.sha256)) ||
            index.retiredLocalizations.contains(localizationDigest(p)) ||
            index.releases.value(releaseKey(p)).toString() != fingerprint(p))
            return Output::failure(indexError(workspaceText("extensions.inconsistentIdentityOrReleaseRecordInThe")));
        if (language) locales.insert(p.locale);
        else plugins.insert(p.pluginId);
        const auto receipt = entry.toObject().value("installation").toObject();
        const auto batch = receipt.value("batch").toString();
        const auto owner = receipt.value("workspace").toString();
        const auto source = receipt.value("root").toString();
        // 旧目录或损坏的可选归属信息均不授予写权限，不妨碍用户启动和单项修复。
        if (receipt.value("hash").toString() == p.packageHash &&
            ((receipt.value("manual") == QJsonValue(true) && receipt.size() == 2) ||
             (!QUuid(batch).isNull() && digest(owner) && !source.isEmpty() && receipt.size() == 4)))
            index.origins.insert(p.moduleId, {p.packageHash, source, batch, owner});
        index.current.insert(p.moduleId, p);
    }
    const auto selected = index.current.constFind(json.value("selectedLanguage").toString());
    if (selected != index.current.cend() && selected->kind == "language") index.selectedLanguage = selected->moduleId;
    return Output::success(std::move(index));
}

/** @brief 暂存目录，参与事务时同时给出暂存内容的摘要。 */
Result<void> prepareSave(QSaveFile& output, const Index& index, QString* nextHash = nullptr)
{
    QJsonArray records;
    for (const auto& p : index.current) {
        auto record = serialize(p);
        // 本地安装属性不影响发布身份。
        if (p.packageBytes > 0) record.insert("packageBytes", static_cast<double>(p.packageBytes));
        if (p.installedAt.isValid()) record.insert("installedAt", p.installedAt.toString(Qt::ISODateWithMs));
        if (p.downloadedFrom) record.insert("downloadedFrom", serialize(*p.downloadedFrom));
        const auto receipt = index.origins.constFind(p.moduleId);
        if (receipt != index.origins.cend()) {
            QJsonObject origin{{"hash", receipt->packageHash}};
            if (receipt->batch.isEmpty()) origin.insert("manual", true);
            else {
                origin.insert("batch", receipt->batch);
                origin.insert("root", receipt->root);
                origin.insert("workspace", receipt->workspace);
            }
            record.insert("installation", origin);
        }
        records.append(record);
    }
    QJsonArray retired;
    for (const auto& hash : index.retired) retired.append(hash);
    QJsonObject state{{"formatVersion", 1}, {"extensions", records}, {"releases", index.releases}, {"retired", retired}};
    if (!index.selectedLanguage.isEmpty()) state.insert("selectedLanguage", index.selectedLanguage);
    if (!index.retiredLocalizations.isEmpty()) {
        QJsonArray languages;
        for (const auto& hash : index.retiredLocalizations) languages.append(hash);
        state.insert("retiredLanguages", languages);
    }
    // 重装相同归档时仍需区分新旧两次发布。
    if (nextHash) state.insert("publication", QUuid::createUuid().toString(QUuid::WithoutBraces));
    const auto bytes = QJsonDocument(state).toJson(QJsonDocument::Compact);
    if (nextHash) *nextHash = detail::sha256(bytes);
    output.setDirectWriteFallback(false);
    if (bytes.size() > maxIndexBytes || !output.open(QIODevice::WriteOnly) ||
        output.write(bytes) != bytes.size())
        return Result<void>::failure(indexError(workspaceText("extensions.cannotAtomicallyPublishTheExtensionCatalog"), ErrorCode::ConfigIo));
    return Result<void>::success();
}

/** @brief 原子替换已审核的目录。 */
Result<void> save(const QDir& root, const Index& index)
{
    QSaveFile output(root.filePath(indexName));
    const auto staged = prepareSave(output, index);
    if (!staged.hasValue()) return staged;
    if (!output.commit())
        return Result<void>::failure(indexError(workspaceText("extensions.cannotAtomicallyPublishTheExtensionCatalog"), ErrorCode::ConfigIo));
    return Result<void>::success();
}

/** @brief 仅在持有目录写锁且没有未决记录时回收旧制品。 */
void collect(const QDir& root, Index& index)
{
    // 回收队列已落盘，清理记录失败时可重复检查缺失的文件。
    bool changed = false;
    for (auto it = index.retired.begin(); it != index.retired.end();) {
        if (detail::reclaimArtifact(root.filePath("artifacts"), *it)) {
            it = index.retired.erase(it);
            changed = true;
        } else ++it;
    }
    if (!redirected(QFileInfo(root.filePath("languages")))) {
        for (auto it = index.retiredLocalizations.begin(); it != index.retiredLocalizations.end();) {
            const auto file = localizationPath(root, *it);
            if (QFile::remove(file) || (!QFileInfo::exists(file) && !QFileInfo(file).isSymLink())) {
                it = index.retiredLocalizations.erase(it);
                changed = true;
            } else ++it;
        }
    }
    if (changed) (void)save(root, index);
}

/** @brief 有界读取并重新计算本地化内容摘要。 */
Result<QByteArray> verifiedLocalizationBytes(const QString& path, const QString& sha256)
{
    using Output = Result<QByteArray>;
    const auto info = QFileInfo(path);
    QFile file(path);
    if (redirected(info) || redirected(QFileInfo(info.absolutePath())) || !info.isFile() ||
        !file.open(QIODevice::ReadOnly))
        return Output::failure(indexError(workspaceText("language.cannotReadTheInstalledLanguagePack"), ErrorCode::ConfigIo));
    const auto bytes = file.read(detail::maxLanguageBytes + 1);
    if (file.error() != QFileDevice::NoError || bytes.size() > detail::maxLanguageBytes ||
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex() != sha256.toLatin1())
        return Output::failure(indexError(workspaceText("language.theLanguagePackHasChangedReviewIt"), ErrorCode::ConfigConflict));
    return Output::success(bytes);
}

/** @brief 读取并验证可用翻译资源。 */
Result<QJsonObject> verifiedLocalizations(const QDir& root, const Package& package)
{
    const auto& hash = localizationDigest(package);
    if (hash.isEmpty()) return Result<QJsonObject>::success({});
    if (!root.isAbsolute() || !digest(hash))
        return Result<QJsonObject>::failure(indexError(workspaceText("extensions.invalidExtensionIdentityInTheCatalog")));
    const auto bytes = verifiedLocalizationBytes(localizationPath(root, hash), hash);
    if (!bytes.hasValue()) return Result<QJsonObject>::failure(bytes.error());
    return detail::readLocalizationSnapshot(bytes.value(), package.kind == "language");
}

/** @brief 原子写入已核验资源，报告是否新增文件。 */
Result<bool> installLocalizations(const QDir& root, const QString& staging, Package& package)
{
    using Output = Result<bool>;
    const auto& hash = localizationDigest(package);
    if (hash.isEmpty()) return Output::success(false);
    const auto bytes = verifiedLocalizationBytes(QDir(staging).filePath(QLatin1String(detail::localizationSnapshotFile)), hash);
    if (!bytes.hasValue()) return Output::failure(bytes.error());
    package.resourcePath = localizationPath(root, hash);
    const QFileInfo resource(package.resourcePath);
    const bool existed = resource.exists();
    QSaveFile output(package.resourcePath);
    if (redirected(QFileInfo(root.filePath("languages"))) || redirected(resource) ||
        !root.mkpath("languages") || !output.open(QIODevice::WriteOnly) ||
        output.write(bytes.value()) != bytes.value().size() || !output.commit())
        return Output::failure(indexError(workspaceText("language.cannotInstallTheLanguagePack"), ErrorCode::ConfigIo));
    return Output::success(!existed);
}

/** @brief 安装不可变制品，仅允许修复可信同摘要的损坏副本。 */
Result<void> installNative(const QString& store, const QString& staging, Package& package, const Index& index)
{
    const auto install = [&] { return module::installModuleArtifact(staging.toStdString(), "module.json", store.toStdString()); };
    const auto installed = [&] {
        auto first = install();
        if (first.hasValue() || !index.current.contains(package.moduleId) ||
            index.current.value(package.moduleId).sha256 != package.sha256)
            return first;
        const auto& phase = first.error().phase;
        if (phase != "module.install.conflict" && phase != "module.hash" && phase != "module.manifest")
            return first;
        QFile manifest(QDir(staging).filePath("module.json"));
        if (!manifest.open(QIODevice::ReadOnly)) return first;
        const auto library = QJsonDocument::fromJson(manifest.readAll()).object().value("library").toString();
        if (library.isEmpty() || !detail::preserveDamagedArtifact(store, package.sha256, library)) return first;
        return install();
    }();
    if (!installed.hasValue()) return Result<void>::failure(installed.error());
    package.manifestPath = QString::fromStdString(installed.value().artifact().manifestPath());
    return Result<void>::success();
}

/** @brief 只将不再由其他选中制品引用的资源加入队列。 */
void retire(Index& index, const Package& package, const Package* replacement = nullptr)
{
    if (package.kind != "language" && (!replacement || package.sha256 != replacement->sha256))
        index.retired.insert(package.sha256);
    const auto& hash = localizationDigest(package);
    if (hash.isEmpty() || (replacement && hash == localizationDigest(*replacement))) return;
    const bool shared = std::any_of(index.current.cbegin(), index.current.cend(), [&](const auto& current) {
        return current.moduleId != package.moduleId && localizationDigest(current) == hash;
    });
    if (!shared) index.retiredLocalizations.insert(hash);
}
}

/** @brief 删除安装选择和默认包移除记录，让下次启动按当前发行清单重新安装。 */
Result<void> detail::prepareInstallationReset(const QDir& root, QSaveFile& output)
{
    auto loaded = load(root);
    if (!loaded.hasValue()) return Result<void>::failure(loaded.error());
    auto previous = std::move(loaded).value();
    Index reset;
    reset.retired = std::move(previous.retired);
    reset.retiredLocalizations = std::move(previous.retiredLocalizations);
    // 全部安装同时移除，共享的本地化资源也只需按摘要回收一次。
    for (const auto& package : previous.current) retire(reset, package);
    return prepareSave(output, reset);
}

/** @brief 同一工作区按规范文件身份比较，不在安装索引保存本地目录名。 */
static QString workspaceIdentity(const QString& file)
{
    if (!QDir::isAbsolutePath(file)) return {};
    auto path = QDir::cleanPath(QFileInfo(file).absoluteFilePath());
#ifdef Q_OS_WIN
    path = path.toCaseFolded();
#endif
    return detail::sha256(path.toUtf8());
}

Result<InstallLedger> Catalog::origins() const
{
    auto loaded = load(QDir(root_));
    if (!loaded.hasValue()) return Result<InstallLedger>::failure(loaded.error());
    auto& index = loaded.value();
    return Result<InstallLedger>::success({std::move(index.origins), workspaceIdentity(workspaceFile_), index.indexHash});
}

Result<void> Catalog::takeOwnership(const QString& moduleId, const QString& expectedHash)
{
    const QDir root(root_);
    QLockFile lock(root.filePath("catalog.lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(writerWaitMs))
        return Result<void>::failure(indexError(workspaceText("extensions.extensionCatalogIsBusy"), ErrorCode::ConfigIo));
    auto ready = detail::writableIndex(root);
    if (!ready.hasValue()) return Result<void>::failure(ready.error());
    auto loaded = load(root);
    if (!loaded.hasValue()) return Result<void>::failure(loaded.error());
    auto& index = loaded.value();
    const auto package = index.current.constFind(moduleId);
    if (package == index.current.cend() || package->packageHash != expectedHash)
        return Result<void>::failure(indexError(workspaceText("extensions.packageChangedSincePreview"), ErrorCode::ConfigConflict));
    if (index.origins.value(moduleId).batch.isEmpty()) return Result<void>::success();
    index.origins.insert(moduleId, {expectedHash, {}, {}, {}});
    return save(root, index);
}

Catalog::Catalog(QString root) : root_(QDir::cleanPath(root)) {}

Result<QVector<Package>> Catalog::installed(LanguageSelection* requestedLanguage) const
{
    const QDir root(root_);
    auto loaded = load(root);
    if (!loaded.hasValue()) return Result<QVector<Package>>::failure(loaded.error());
    auto index = std::move(loaded).value();
    if (requestedLanguage) {
        *requestedLanguage = {index.selectedLanguage, false};
        const auto package = index.current.constFind(requestedLanguage->moduleId);
        if (package != index.current.cend())
            requestedLanguage->resourceValid = verifiedLocalizations(root, *package).hasValue();
    }
    return Result<QVector<Package>>::success(index.current.values().toVector());
}

Result<Package> Catalog::install(const QString& file, const QString& expectedPackageHash, const QString& expectedModuleId,
                                 std::optional<QString> expectedInstalledHash,
                                 std::optional<UpdateSource> downloadedFrom, std::optional<QString> verifiedLegacyHash)
{
    return installPackage(file, expectedPackageHash, expectedModuleId, std::move(expectedInstalledHash),
                          std::move(downloadedFrom), std::move(verifiedLegacyHash), false);
}

Result<void> Catalog::installDefault(const QString& file, const QString& sha256)
{
    const auto installed = installPackage(file, sha256, {}, {}, {}, {}, true);
    return installed.hasValue() ? Result<void>::success() : Result<void>::failure(installed.error());
}

Result<void> Catalog::recover(const QString& workspaceFile)
{
    const QDir root(root_);
    if (!root.isAbsolute())
        return Result<void>::failure(indexError(workspaceText("extensions.anAbsoluteExtensionDirectoryIsRequired")));
    if (root.exists()) {
        QLockFile lock(root.filePath("catalog.lock"));
        lock.setStaleLockTime(0);
        if (!lock.tryLock(writerWaitMs))
            return Result<void>::failure(indexError(workspaceText("extensions.extensionCatalogIsBusy"), ErrorCode::ConfigIo));
        const auto result = detail::recoverPublication(root, workspaceFile);
        if (!result.hasValue()) return result;
    }
    workspaceFile_ = workspaceFile;
    return Result<void>::success();
}

Result<void> Catalog::collectRetired()
{
    const QDir root(root_);
    if (!root.isAbsolute())
        return Result<void>::failure(indexError(workspaceText("extensions.anAbsoluteExtensionDirectoryIsRequired")));
    if (!root.exists()) return Result<void>::success();
    QLockFile lock(root.filePath("catalog.lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(writerWaitMs)) return Result<void>::failure(indexError(workspaceText("extensions.extensionCatalogIsBusy"), ErrorCode::ConfigIo));
    auto ready = detail::writableIndex(root);
    if (!ready.hasValue()) return Result<void>::failure(ready.error());
    auto loaded = load(root);
    if (!loaded.hasValue()) return Result<void>::failure(loaded.error());
    collect(root, loaded.value());
    return Result<void>::success();
}

namespace {
/** @brief 当前索引锁与两代制品的持有者。退出前必须区分取消、已提交和未决状态。 */
struct PendingIndex {
    /** @brief 先建立句柄，获取锁后才读索引。 */
    explicit PendingIndex(const QString& directory)
        : root(directory), lock(root.filePath("catalog.lock")), output(root.filePath(indexName)) {}
    QDir root;
    QLockFile lock;
    QSaveFile output;
    Index index;
    detail::Publication publication;
    QStringList newArtifacts, newLocalizations;
    bool journaled = false, done = false;
    /** @brief 未提交且没有未决恢复信息时才清理本次新建的制品。 */
    ~PendingIndex()
    {
        if (!done && lock.isLocked()) (void)abort();
    }
    /** @brief 封存未决操作，禁止继续使用旧的提交许可。 */
    void retain()
    {
        if (!done) {
            done = true;
            lock.unlock();
        }
    }
    /** @brief 只允许撤销未落盘的候选。冲突时保留旧、新制品和日志。 */
    Result<void> abort()
    {
        if (done) return Result<void>::failure(indexError(workspaceText("extensions.packageChangedSincePreview"), ErrorCode::ConfigConflict));
        if (journaled) {
            auto released = publication.abort();
            if (!released.hasValue()) return released;
        }
        for (const auto& hash : newArtifacts)
            (void)detail::reclaimArtifact(root.filePath("artifacts"), hash);
        if (!redirected(QFileInfo(root.filePath("languages"))))
            for (const auto& path : newLocalizations) (void)QFile::remove(path);
        retain();
        return Result<void>::success();
    }
    /** @brief 索引提交即为发布。提交后的清理失败交给下次恢复，禁止上层回退已发布的配置。 */
    Result<void> publish()
    {
        if (done) return Result<void>::failure(indexError(workspaceText("extensions.packageChangedSincePreview"), ErrorCode::ConfigConflict));
        const auto checked = publication.verify();
        if (!checked.hasValue()) return checked;
        if (!output.commit())
            return Result<void>::failure(indexError(workspaceText("extensions.cannotAtomicallyPublishTheExtensionCatalog"), ErrorCode::ConfigIo));
        if (publication.finish().hasValue()) collect(root, index);
        retain();
        return Result<void>::success();
    }
};

/** @brief 复核审阅时的安装身份、来源和依赖，暂存单个包。 */
Result<Package> stagePackage(PendingIndex& batch, const ReviewedPackage& review, bool seed)
{
    using Output = Result<Package>;
    auto& index = batch.index;
    const auto& root = batch.root;
    const auto& [file, expectedPackageHash, expectedModuleId, expectedInstalledHash, downloadedFrom, verifiedLegacyHash, reuse] = review;
    if (reuse) {
        const auto installed = index.current.constFind(expectedModuleId);
        if (installed == index.current.cend() || installed->packageHash != expectedPackageHash ||
            expectedInstalledHash != expectedPackageHash)
            return Output::failure(indexError(workspaceText("extensions.theInstalledVersionChangedAfterPreviewReview"), ErrorCode::ConfigConflict));
        return Output::success(*installed);
    }
    QTemporaryDir staging;
    if (!staging.isValid()) return Output::failure(indexError(workspaceText("extensions.cannotCreateStagingDirectory"), ErrorCode::ConfigIo));
    auto unpacked = detail::unpack(file, staging.path());
    if (!unpacked.hasValue()) return Output::failure(unpacked.error());
    auto p = std::move(unpacked).value();
    if (p.packageHash != expectedPackageHash) return Output::failure(indexError(workspaceText("extensions.packageChangedSincePreview")));
    if (!expectedModuleId.isEmpty() && p.moduleId != expectedModuleId)
        return Output::failure(indexError(workspaceText("extensions.theSelectedPackageHasADifferentModule")));

    const bool language = p.kind == "language";
    if (!root.mkpath(language ? "." : "artifacts"))
        return Output::failure(indexError(workspaceText("extensions.cannotOpenExtensionStorage"), ErrorCode::ConfigIo));
    const auto selected = index.current.constFind(p.moduleId);
    if (seed) {
        const auto releases = index.releases.keys();
        const auto module = p.moduleId + '/';
        // 保留卸载记录，防止默认包再次自动安装。
        if (std::any_of(releases.cbegin(), releases.cend(), [&](const QString& key) { return key.startsWith(module); }))
            return Output::success(std::move(p));
    }
    if (expectedInstalledHash && *expectedInstalledHash !=
            (selected == index.current.cend() ? QString{} : selected->packageHash))
        return Output::failure(indexError(workspaceText("extensions.theInstalledVersionChangedAfterPreviewReview"), ErrorCode::ConfigConflict));
    if (downloadedFrom) {
        auto source = detail::readUpdateSource(serialize(*downloadedFrom));
        if (!source.hasValue()) return Output::failure(source.error());
        const auto verified = std::move(source).value();
        if (p.updateSource && *p.updateSource != verified)
            return Output::failure(indexError(workspaceText("github.repositoryChanged"), ErrorCode::ConfigConflict));
        if (selected != index.current.cend()) {
            const auto origin = selected->updateSource ? selected->updateSource : selected->downloadedFrom;
            const bool sourceNotAuthorized = (origin && origin != downloadedFrom) || p.updateSource != downloadedFrom;
            const bool attachLegacyBusiness = p.kind == "business" && selected->publisher == p.publisher &&
                !p.publisher.isEmpty() && (origin || (verifiedLegacyHash && *verifiedLegacyHash == selected->packageHash));
            const bool unreviewedFirstSource = !selected->updateSource &&
                ((p.kind != "language" && !attachLegacyBusiness) || !expectedInstalledHash ||
                selected->kind != p.kind || selected->pluginId != p.pluginId ||
                QVersionNumber::fromString(p.version) <= QVersionNumber::fromString(selected->version));
            if (sourceNotAuthorized || unreviewedFirstSource)
                return Output::failure(indexError(workspaceText("github.repositoryChanged"), ErrorCode::ConfigConflict));
        }
        p.downloadedFrom = verified;
    }
    const auto identity = fingerprint(p);
    const auto published = index.releases.value(releaseKey(p));
    if (!published.isUndefined() && published.toString() != identity) {
        // 旧读取器可能忽略同一制品的新属性。仅允许已审阅的完全相同归档补全属性。
        const bool sameLegacyRelease = selected != index.current.cend() && selected->version == p.version &&
            selected->packageHash == p.packageHash && published.toString() == fingerprint(p, ReleaseFields::BeforeResources);
        if (!sameLegacyRelease)
            return Output::failure(indexError(workspaceText("extensions.thisModuleVersionWasAlreadyPublishedWith")));
    }
    bool localizationReferenced = false;
    const auto& localization = localizationDigest(p);
    for (const auto& current : index.current) {
        if (current.moduleId == p.moduleId &&
            (current.pluginId != p.pluginId || current.kind != p.kind || current.locale != p.locale))
            return Output::failure(indexError(workspaceText("extensions.anUpdateCannotChangeTheExtensionS")));
        if (!p.pluginId.isEmpty() && current.pluginId == p.pluginId && current.moduleId != p.moduleId)
            return Output::failure(indexError(workspaceText("extensions.thePluginIDAlreadyBelongsToAnother")));
        if (!p.locale.isEmpty() && current.locale == p.locale && current.moduleId != p.moduleId)
            return Output::failure(indexError(workspaceText("language.selectionChanged")));
        localizationReferenced |= !localization.isEmpty() && localizationDigest(current) == localization;
    }
    const auto resource = installLocalizations(root, staging.path(), p);
    if (!resource.hasValue()) return Output::failure(resource.error());
    if (resource.value() && !localizationReferenced) batch.newLocalizations.push_back(p.resourcePath);
    if (!language) {
        const auto existing = QFileInfo::exists(root.filePath("artifacts/" + p.sha256)) ||
            std::any_of(index.current.cbegin(), index.current.cend(), [&](const auto& row) { return row.sha256 == p.sha256; });
        const auto artifact = installNative(root.filePath("artifacts"), staging.path(), p, index);
        if (!artifact.hasValue()) return Output::failure(artifact.error());
        if (!existing) batch.newArtifacts.push_back(p.sha256);
    }
    const auto previous = index.current.constFind(p.moduleId);
    const bool sameArchive = previous != index.current.cend() && previous->packageHash == p.packageHash;
    p.installedAt = sameArchive && previous->installedAt.isValid() ? previous->installedAt : QDateTime::currentDateTimeUtc();
    if (previous != index.current.cend()) retire(index, *previous, &p);
    if (!language) index.retired.remove(p.sha256);
    index.retiredLocalizations.remove(localization);
    index.releases.insert(releaseKey(p), identity);
    index.current.insert(p.moduleId, p);
    return Output::success(std::move(p));
}

/** @brief 只有同次新装且没有原配置的成员可以随套件管理。复用及升级维持原来的所有者。 */
void recordOrigins(Index& index, const QMap<QString, Package>& previous, const QString& workspace,
                   const QVector<Package>& packages)
{
    const auto& root = packages.first().moduleId;
    const auto owner = workspaceIdentity(workspace);
    QString batch;
    QSet<QString> retained;
    if (packages.size() > 1 && !previous.contains(root) && !owner.isEmpty()) {
        const auto baseline = loader::readConfigurationFile(workspace);
        if (baseline.hasValue()) {
            if (!baseline.value().version.exists) batch = QUuid::createUuid().toString(QUuid::WithoutBraces);
            else {
                const auto config = loader::parseConfiguration(baseline.value().text);
                if (config.hasValue()) {
                    for (const auto& entry : config.value().structure().entries())
                        retained.insert(QString::fromStdString(entry.second.plugin));
                    if (!retained.contains(packages.first().pluginId))
                        batch = QUuid::createUuid().toString(QUuid::WithoutBraces);
                }
            }
        }
    }
    for (const auto& package : packages) {
        const auto id = package.moduleId;
        if (previous.contains(id)) {
            auto old = index.origins.find(id);
            if (old != index.origins.end()) old->packageHash = package.packageHash;
            continue;
        }
        InstallOrigin origin{package.packageHash, {}, {}, {}};
        if (!batch.isEmpty() && !retained.contains(package.pluginId)) origin = {package.packageHash, root, batch, owner};
        index.origins.insert(id, origin);
    }
}

/** @brief 一次锁定并暂存全部配套包，发布操作和取消操作互斥。 */
Result<PreparedInstall> prepareInstall(const QString& directory, const QString& workspace,
                                      const std::vector<ReviewedPackage>& selected, bool seed)
{
    using Output = Result<PreparedInstall>;
    const auto conflict = [] { return Output::failure(indexError(workspaceText("extensions.packageChangedSincePreview"), ErrorCode::ConfigConflict)); };
    if (selected.empty() || selected.front().reuse) return conflict();
    auto pending = std::make_shared<PendingIndex>(directory);
    const auto& root = pending->root;
    if (!root.isAbsolute() || !root.mkpath("."))
        return Output::failure(indexError(workspaceText("extensions.cannotOpenExtensionStorage"), ErrorCode::ConfigIo));
    pending->lock.setStaleLockTime(0);
    if (!pending->lock.tryLock(writerWaitMs))
        return Output::failure(indexError(workspaceText("extensions.extensionCatalogIsBusy"), ErrorCode::ConfigIo));
    auto baseline = detail::writableIndex(root);
    if (!baseline.hasValue()) return Output::failure(baseline.error());
    auto loaded = load(root);
    if (!loaded.hasValue()) return Output::failure(loaded.error());
    pending->index = std::move(loaded).value();

    const auto previous = pending->index.current;
    PreparedInstall prepared;
    auto primary = stagePackage(*pending, selected.front(), seed);
    if (!primary.hasValue()) return Output::failure(primary.error());
    prepared.packages.append(std::move(primary).value());
    const auto links = prepared.packages.front().companions;
    std::size_t position = 1;
    for (const auto& link : links) {
        if (position == selected.size() || selected[position].moduleId != link.moduleId) {
            if (link.optional) continue;
            return conflict();
        }
        const auto& candidate = selected[position++];
        const auto installed = pending->index.current.value(link.moduleId);
        if (!installed.moduleId.isEmpty() &&
            (installed.updateSource != UpdateSource{link.repository, link.repositoryId} ||
             (!candidate.reuse && matchesCompanion(link, installed) &&
              installed.workbenchContract == prepared.packages.front().workbenchContract))) return conflict();
        auto staged = stagePackage(*pending, candidate, false);
        if (!staged.hasValue()) return Output::failure(staged.error());
        if (!matchesCompanion(link, staged.value()) ||
            QVersionNumber::fromString(staged.value().version) < QVersionNumber::fromString(installed.version))
            return conflict();
        prepared.packages.append(std::move(staged).value());
    }
    if (position != selected.size()) return conflict();
    if (!seed) recordOrigins(pending->index, previous, workspace, prepared.packages);
    QString nextHash;
    const auto staged = prepareSave(pending->output, pending->index, &nextHash);
    if (!staged.hasValue()) return Output::failure(staged.error());
    auto recorded = pending->publication.begin(root, baseline.value(), nextHash);
    if (!recorded.hasValue()) return Output::failure(recorded.error());
    pending->journaled = true;
    prepared.bindWorkspace = [pending, workspace](const std::string& target, const std::string& rollback) {
        if (pending->done) return Result<void>::failure(indexError(workspaceText("extensions.packageChangedSincePreview"), ErrorCode::ConfigConflict));
        return pending->publication.bind(workspace, target, rollback);
    };
    prepared.commit = [pending] { return pending->publish(); };
    prepared.abort = [pending] { return pending->abort(); };
    prepared.retainForRecovery = [pending] { pending->retain(); };
    return Output::success(std::move(prepared));
}
}

Result<PreparedInstall> Catalog::prepareLinkedInstall(const std::vector<ReviewedPackage>& selected)
{
    return prepareInstall(root_, workspaceFile_, selected, false);
}

Result<Package> Catalog::installPackage(const QString& file, const QString& expectedPackageHash, const QString& expectedModuleId,
                                        std::optional<QString> expectedInstalledHash,
                                        std::optional<UpdateSource> downloadedFrom, std::optional<QString> verifiedLegacyHash,
                                        bool seed)
{
    auto prepared = prepareInstall(root_, workspaceFile_, {{file, expectedPackageHash, expectedModuleId, expectedInstalledHash,
                                            downloadedFrom, verifiedLegacyHash}}, seed);
    if (!prepared.hasValue()) return Result<Package>::failure(prepared.error());
    auto staged = std::move(prepared).value();
    auto result = staged.commit();
    if (!result.hasValue()) return Result<Package>::failure(result.error());
    return Result<Package>::success(std::move(staged.packages.front()));
}

Result<void> Catalog::removeInstallation(const QString& moduleId, const QString& expectedPackageHash,
                                 const std::function<Result<void>()>& deleteData)
{
    const auto noInstallation = [&] {
        return deleteData ? Result<void>::failure(indexError(workspaceText("extensions.extensionIsNoLongerInstalled"),
                                                            ErrorCode::ConfigConflict)) : Result<void>::success();
    };
    const QDir root(root_);
    if (!root.isAbsolute()) return Result<void>::failure(indexError(workspaceText("extensions.anAbsoluteExtensionDirectoryIsRequired")));
    if (!root.exists()) return noInstallation();
    QLockFile lock(root.filePath("catalog.lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(writerWaitMs)) return Result<void>::failure(indexError(workspaceText("extensions.extensionCatalogIsBusy"), ErrorCode::ConfigIo));
    auto ready = detail::writableIndex(root);
    if (!ready.hasValue()) return Result<void>::failure(ready.error());
    auto loaded = load(root);
    if (!loaded.hasValue()) return Result<void>::failure(loaded.error());
    auto index = std::move(loaded).value();
    auto current = index.current.find(moduleId);
    if (current == index.current.end()) return noInstallation();
    if (current->packageHash != expectedPackageHash)
        return Result<void>::failure(indexError(workspaceText("extensions.theInstalledVersionChangedReviewItBefore"),
                                                ErrorCode::ConfigConflict));
    // 已映射的模块允许保留到宿主退出。
    if (index.selectedLanguage == moduleId) index.selectedLanguage.clear();
    retire(index, *current);
    index.origins.remove(moduleId);
    index.current.erase(current);
    if (!deleteData) {
        const auto committed = save(root, index);
        if (committed.hasValue()) collect(root, index);
        return committed;
    }
    QSaveFile output(root.filePath(indexName));
    const auto staged = prepareSave(output, index);
    if (!staged.hasValue()) return staged;
    const auto cleaned = deleteData();
    if (!cleaned.hasValue()) return cleaned;
    if (!output.commit())
        return Result<void>::failure(indexError(workspaceText("extensions.dataDeletedRemovalNeedsRetry"), ErrorCode::ConfigIo));
    collect(root, index);
    return Result<void>::success();
}

Result<Language> Catalog::selectedLanguage() const
{
    using Output = Result<Language>;
    const QDir root(root_);
    if (!root.isAbsolute() || !root.exists()) return Output::success({});

    const auto index = load(root);
    if (!index.hasValue() || index.value().selectedLanguage.isEmpty()) return Output::success({});
    const auto& package = index.value().current.value(index.value().selectedLanguage);
    const auto messages = verifiedLocalizations(root, package);
    if (!messages.hasValue()) return Output::success({});
    return Output::success({package.locale, package.moduleId, package.sha256, messages.value()});
}

Result<QJsonObject> Catalog::localizations(const Package& package) const
{
    return verifiedLocalizations(QDir(root_), package);
}

Result<void> Catalog::selectLanguage(const QString& moduleId, const QString& expectedPackageHash, bool enable)
{
    const QDir root(root_);
    if (!root.isAbsolute() || !root.exists())
        return Result<void>::failure(indexError(workspaceText("language.selectionChanged"), ErrorCode::ConfigConflict));
    QLockFile lock(root.filePath("catalog.lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(writerWaitMs)) return Result<void>::failure(indexError(workspaceText("extensions.extensionCatalogIsBusy"), ErrorCode::ConfigIo));
    auto ready = detail::writableIndex(root);
    if (!ready.hasValue()) return Result<void>::failure(ready.error());
    auto loaded = load(root);
    if (!loaded.hasValue()) return Result<void>::failure(loaded.error());
    auto index = std::move(loaded).value();
    const auto package = index.current.constFind(moduleId);
    if (package == index.current.cend() || package->kind != "language" || package->packageHash != expectedPackageHash)
        return Result<void>::failure(indexError(workspaceText("language.theLanguagePackHasChangedReviewIt"), ErrorCode::ConfigConflict));
    if (enable) {
        const auto messages = verifiedLocalizations(root, *package);
        if (!messages.hasValue()) return Result<void>::failure(messages.error());
        if (index.selectedLanguage == moduleId) return Result<void>::success();
        index.selectedLanguage = moduleId;
    } else {
        if (index.selectedLanguage.isEmpty()) return Result<void>::success();
        if (index.selectedLanguage != moduleId)
            return Result<void>::failure(indexError(workspaceText("language.selectionChanged"), ErrorCode::ConfigConflict));
        index.selectedLanguage.clear();
    }
    return save(root, index);
}
}
