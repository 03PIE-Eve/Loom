#pragma once
#include <QString>
#include <memory>

namespace plugin_runtime::workbench {
std::shared_ptr<void> enterWorkbench();
bool clearPlatformSettings(const QString& profile);
int uninstallLocalData(const char* version);
}
