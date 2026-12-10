/** @file qt_file.hpp
 * @brief 提供独立的 Qt 配置文件事务，不接管目标修订、运行状态或文件 watcher。
 */
#pragma once
#include <plugin_runtime/loader/file.hpp>
#include <plugin_runtime/loader/yaml.hpp>
#include <QString>

namespace plugin_runtime::loader {
/** @brief 同步有界读取本地绝对路径，保留原始字节及 SHA256；不存在是有效基线。 */
Result<ConfigurationFileSnapshot> readConfigurationFile(const QString& path, ConfigurationFileLimits limits = {});
/** @brief 持同路径协作锁比较磁盘基线，以 QSaveFile 提交有效候选；不运行事件循环，不允许直接覆盖回退。 */
Result<ConfigurationFileCommit> commitConfigurationFile(const QString& path, const ValidatedCandidate& target,
    const ConfigurationFileVersion& expected, ConfigurationFileLimits limits = {});
/** @brief 对已解析的离线工作区做同样的文件比较交换。只保障结构和磁盘版本，不验证运行时架构。 */
Result<ConfigurationFileCommit> commitParsedConfigurationFile(const QString& path, const ParsedConfiguration& target,
    const ConfigurationFileVersion& expected, ConfigurationFileLimits limits = {});
/** @brief 同路径恢复通过结构校验的原始快照。保留原字节，并在磁盘版本变化时返回冲突。 */
Result<ConfigurationFileCommit> restoreConfigurationFile(const ConfigurationFileVersion& expected,
    const ConfigurationFileSnapshot& original, ConfigurationFileLimits limits = {});
} // namespace plugin_runtime::loader
