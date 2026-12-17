/** @file document.hpp
 * @brief 文档的公开契约，不引用提供者、增强或宿主接口。
 */
#pragma once
#include <plugin_runtime/service.hpp>
#include <QString>

namespace plugin_runtime::sample {
inline const ServiceKey documentKey{"sample.document"};
/** @brief 草稿仅归本次文档激活所有。导出开始时取快照，提交前等待调用方确认。 */
struct Document {
    QString draft;
    /** @brief 由服务绑定释放文档。 */
    virtual ~Document() = default;
    /** @brief 将草稿写入暂存文件，确认后再原子发布。 */
    virtual Task<void> exportDraft(QString path, Task<void> ready, std::shared_ptr<IScheduler> owner) const = 0;
};
} // namespace plugin_runtime::sample
