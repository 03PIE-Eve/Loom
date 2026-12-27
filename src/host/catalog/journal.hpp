/** @file journal.hpp
 * @brief 安装索引和工作区的崩溃恢复。调用方在整个事务期间持有用户目录写锁。
 */
#pragma once
#include <plugin_runtime/result.hpp>
#include <QDir>
#include <QJsonObject>
#include <QSaveFile>

namespace plugin_runtime::extensions::detail {
/** @brief 索引读取和摘要计算共用的最大输入字节数。 */
inline constexpr int maxIndexBytes = 32 * 1024 * 1024;
/** @brief 必须用实际落盘的原始字节计算，不从反序列化后的集合重新编码。 */
QString sha256(const QByteArray& bytes);
/** @brief 检查未完成事务并读取当前索引摘要。空值代表索引尚不存在。 */
Result<QString> writableIndex(const QDir& root);
/** @brief 显式删除平台配置时暂存仅含回收队列的索引。调用方持有目录锁并负责原子提交。 */
Result<void> prepareInstallationReset(const QDir& root, QSaveFile& output);
/** @brief 校验事务与实际索引的关系，仅允许对宿主绑定的配置文件恢复原文。 */
Result<void> recoverPublication(const QDir& root, const QString& workspace);

/** @brief 一次暂存所需的落盘凭据，不接受记录中声明的文件路径作为写入目标。 */
class Publication {
public:
    /** @brief 写入新旧两个选择的摘要。未决或过期选择会被拒绝。 */
    Result<void> begin(const QDir& root, const QString& before, const QString& after);
    /** @brief 应用前固定文件原文、保存目标和可选的会话回滚目标。 */
    Result<void> bind(const QString& workspace, const std::string& target, const std::string& rollback = {});
    /** @brief 提交前确认索引仍为之前的版本，且配置已经保存。 */
    Result<void> verify() const;
    /** @brief 只在索引和工作区均未改变或者已完整回退后撤销记录。 */
    Result<void> abort() const;
    /** @brief 索引已提交，只有日志仍匹配本操作才允许清除。 */
    Result<void> finish() const;
private:
    /** @brief 原子更新当前操作拥有的事务记录。 */
    Result<void> store(QJsonObject state);
    /** @brief 二次核对落盘事务归属，拒绝外部替换过的日志和索引。 */
    Result<void> check(const QString& indexHash) const;
    QDir root_;
    QString workspace_;
    QJsonObject state_;
    QString journalHash_;
};
}
