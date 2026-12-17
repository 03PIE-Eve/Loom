/** @file document.cpp
 * @brief 独立的文档包，只向服务注册表发布本代草稿及异步导出能力。
 */
#include "document.hpp"
#include "fixture.hpp"
#include <QSaveFile>
#include <stdexcept>

namespace plugin_runtime::sample {
namespace {
/** @brief 导出跨越其他插件的启停和换版，服务租约与打开的文件都保留到提交。 */
struct Editor final : Document {
    /** @brief 后续编辑不影响已经提交导出的字节。 */
    Task<void> exportDraft(QString path, Task<void> ready, std::shared_ptr<IScheduler> owner) const override
    {
        const auto bytes = draft.toUtf8();
        auto file = std::make_shared<QSaveFile>(path);
        if (!file->open(QIODevice::WriteOnly) || file->write(bytes) != bytes.size() || !file->flush())
            return failedTask(makeError(ErrorCode::CallbackFailed, file->errorString().toStdString()));
        return ready.thenOn(std::move(owner), [file](const Result<void>& gate) {
            gate.value();
            if (!file->commit()) throw std::runtime_error(file->errorString().toStdString());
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
