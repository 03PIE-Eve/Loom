/** @file workspace_purge.hpp
 * @brief 跟踪用户目录内的工作区文件，以宿主租约保护跨进程数据清理。
 */
#pragma once
#include <plugin_runtime/extensions/catalog.hpp>
#include <plugin_runtime/loader/session.hpp>
#include <plugin_runtime/loader/qt_file.hpp>
#include <QDir>
#include <QSet>
#include <QLockFile>
#include <memory>

namespace plugin_runtime::workbench {
/** @brief 每个宿主在读取工作区前取得一个租约，直至工作区释放。 */
class WorkspacePurgeRegistry {
public:
    /** @brief 以宿主确定的用户级目录作为租约根。 */
    explicit WorkspacePurgeRegistry(QString root);
    /** @brief 在进入工作区前建立排他探测锁，已有清理计划时拒绝进入。 */
    Result<void> enter();
    /** @brief 登记用于今后清理的规范配置文件绝对路径。 */
    Result<void> remember(const QString& path);
    /** @brief 优先登记当前工作区，存在旧默认工作区时一并登记。 */
    Result<void> track(const QString& path);
    /** @brief 仅持有有效租约的宿主可访问当前工作区。 */
    bool active() const { return lease_ && lease_->isLocked(); }

    /** @brief 一次登记扫描的只读影响范围。共享进程存在时只能变更当前工作区。 */
    struct Scope {
        std::unique_ptr<QLockFile> gate;
        QMap<QString, QString> versions;
        QSet<QString> otherPlugins, otherModules;
        bool exclusive = true;
        /** @brief 在目录实际提交前复核外部编辑和当前配置保存结果。 */
        Result<void> verify(const loader::ConfigurationFileVersion& baseline) const;
    };
    /** @brief 持有进程登记门锁，核对已登记的配置及引用，禁用条目也保留。 */
    Result<Scope> inspect(const loader::ConfigurationFileVersion& baseline) const;

    /** @brief 离线修改使用前后文件版本保护提交与恢复。 */
    struct OfflineEdit {
        QString path;
        loader::ConfigurationFileSnapshot before;
        loader::ParsedConfiguration after;
        std::optional<loader::ConfigurationFileVersion> written;
    };

    /** @brief 宿主持有离线修改及独占门锁，直至卸载事务提交或回滚。 */
    struct Purge {
        QStringList configurations;
        std::string currentAlias;
        std::unique_ptr<QLockFile> gate;
        std::vector<OfflineEdit> offline;
        /** @brief 写入离线配置，遇到文件冲突时停止。 */
        Result<void> applyOffline();
        /** @brief 保留事务开始后的外部编辑，恢复其余已写入的配置。 */
        Result<void> restoreOffline();
    };

    /** @brief 排除其他活动宿主，逐一验证受影响的离线配置及当前磁盘版本。 */
    Result<Purge> plan(const extensions::Package& package, const loader::ParsedConfiguration& current,
                       const loader::ConfigurationFileVersion& currentBaseline) const;
private:
    using Visit = std::function<Result<void>(const QString&, const loader::ConfigurationFileSnapshot&,
                                             const loader::ParsedConfiguration&, bool)>;
    /** @brief 清理与组合审阅共用同一登记、租约和磁盘基线核验。 */
    Result<Scope> scan(const loader::ConfigurationFileVersion& baseline, const Visit& visit) const;
    /** @brief 串行化工作区进程的加入、路径登记和清理。 */
    Result<std::unique_ptr<QLockFile>> lock() const;
    /** @brief 限长读取登记表并拒绝异常路径。 */
    Result<QStringList> paths() const;
    QDir root_;
    QString leasePath_;
    std::unique_ptr<QLockFile> lease_;
};
}
