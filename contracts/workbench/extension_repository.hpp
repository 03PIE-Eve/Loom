#pragma once

#include <plugin_runtime/task.hpp>
#include <QString>

namespace plugin_runtime::workbench {
/** Optional read-only capability of the scoped workspace extension session. */
class ExtensionRepositoryService {
public:
    virtual ~ExtensionRepositoryService() = default;
    virtual Task<qint64> repositoryStars(QString extensionId) = 0;
};
}
