/** @file document.cpp
 * @brief 独立的文档包，只向服务注册表发布本代草稿及异步导出能力。
 */
#include "document.hpp"
#include "fixture.hpp"
#include <QSaveFile>
#include <stdexcept>

namespace plugin_runtime::sample {
namespace {
/** @brief 写入在调度器上完成，原调用持有服务租约直至写入回执结算。 */
struct Editor final : Document {
    /** @brief 后续编辑不影响已经提交导出的字节。 */
    Task<void> exportDraft(QString path, Task<void> ready, std::shared_ptr<IScheduler> owner) const override
    {
        return ready.thenOn(std::move(owner), [path = std::move(path), bytes = draft.toUtf8()](const Result<void>& gate) {
            gate.value();
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
                throw std::runtime_error(file.errorString().toStdString());
        });
    }
};
} // namespace
module::QtServices services() { return {{}, {ServiceOutput::of<Document>(documentKey)}}; }

Task<void> activate(Context context)
{
    const auto result = context.provide<Document>(documentKey, std::make_shared<Editor>());
    return result.hasValue() ? completedTask() : failedTask(result.error());
}
} // namespace plugin_runtime::sample
