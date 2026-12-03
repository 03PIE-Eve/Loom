/** @file workspace_source.hpp
 * @brief 工作台装配与离线诊断共用的工作区读取和结构检查。
 */
#pragma once
#include <plugin_runtime/loader/qt_file.hpp>
#include <QDir>

namespace plugin_runtime::workbench {
class ProductProfile;

/** @brief 已读取的磁盘基线、应用文本及结构化配置。 */
struct WorkspaceSource {
    loader::ConfigurationFileSnapshot disk;
    std::string text;
    loader::ParsedConfiguration target;
};

/** @brief 会话和离线读取共用同一工作区原文上限，以便重开已保存的规范 YAML。 */
loader::YamlLimits workspaceYamlLimits();

/** @brief 读取 session.yaml；缺文件使用调用者提供的初始文本。 */
Result<WorkspaceSource> readWorkspaceSource(const QDir& directory, std::string initial);

/** @brief 工作区声明不得取得系统插件身份。Profile 缺失时仍检查平台保留身份。 */
Result<void> checkWorkspaceIdentities(const loader::ParsedConfiguration& target, const ProductProfile* profile);
}
