#pragma once

class QApplication;
class QDir;

namespace plugin_runtime::workbench {
void applyBrand(QApplication& application, const QDir& defaults, const QDir& overrides);
}
