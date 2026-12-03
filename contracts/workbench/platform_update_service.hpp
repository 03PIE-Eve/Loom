#pragma once

#include <plugin_runtime/ui/extensions.hpp>

namespace plugin_runtime::workbench {
struct PlatformUpdateStatus {
    QString currentVersion, currentMarkdown, candidateMarkdown, error;
    std::optional<ui::ExtensionRelease> candidate;
    bool supported = false, checking = false, checked = false;
};

/** Optional platform release discovery capability on the scoped workspace extension session. */
class PlatformUpdateService {
public:
    virtual ~PlatformUpdateService() = default;
    virtual PlatformUpdateStatus platformUpdateStatus() const = 0;
    virtual Task<void> checkPlatformUpdates() = 0;
};
}
