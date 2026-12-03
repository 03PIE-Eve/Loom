#pragma once
#include <plugin_runtime/extensions/catalog.hpp>

namespace plugin_runtime::workbench {
inline bool supportsWorkbenchContract(const extensions::Package& package, const QString& contract)
{
    if (package.workbenchContract.isEmpty()) return package.kind != QLatin1String("desktop");
    return package.workbenchContract == contract;
}
}
