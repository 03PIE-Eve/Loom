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
}
