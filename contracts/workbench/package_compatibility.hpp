/** @file package_compatibility.hpp
 * @brief 工作台审核、安装和加载扩展时共用的契约判定。
 */
#pragma once
#include <plugin_runtime/extensions/catalog.hpp>

namespace plugin_runtime::workbench {
/** @brief 原生包必须显式声明匹配的宿主契约。语言资源沿用独立格式。 */
inline bool supportsWorkbenchContract(const extensions::Package& package, const QString& contract)
{
    if (package.kind == QLatin1String("language")) return package.workbenchContract.isEmpty();
    return !contract.isEmpty() && package.workbenchContract == contract;
}

/** @brief 同一工作区内普通单包的安装方式，冲突时禁止改用重启路径。 */
enum class InstalledUpdateMode { OnRestart, WhenIdle, Conflict };

/** @brief 管理器在预览时判定，宿主持锁后按实际制品复核。旧版只能在重启后装载。 */
inline InstalledUpdateMode installedUpdateMode(const extensions::Package& current,
                                               const extensions::Package& next, const QString& contract)
{
    if (current.packageHash.isEmpty() || current.sha256 == next.sha256 ||
        current.lifecycle != "replaceWhenIdle" || next.lifecycle != "replaceWhenIdle" ||
        (next.kind != "business" && next.kind != "service") || !next.companions.empty())
        return InstalledUpdateMode::OnRestart;
    if (current.moduleId != next.moduleId || current.pluginId != next.pluginId || current.kind != next.kind ||
        current.updateSource != next.updateSource || current.stateTransfer != next.stateTransfer ||
        !current.companions.empty() || !supportsWorkbenchContract(current, contract) ||
        !supportsWorkbenchContract(next, contract))
        return InstalledUpdateMode::Conflict;
    const auto before = QVersionNumber::fromString(current.version);
    const auto after = QVersionNumber::fromString(next.version);
    if (before.isNull() || after.isNull() || before == after) return InstalledUpdateMode::Conflict;
    return before < after ? InstalledUpdateMode::WhenIdle : InstalledUpdateMode::OnRestart;
}
}
