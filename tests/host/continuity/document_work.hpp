/** @file document_work.hpp
 * @brief 在可移植 Core 和 Qt 宿主内复用同一组文档、编辑与异步导出断言。
 */
#pragma once
#include <plugin_runtime/kernel.hpp>
#include <memory>
#include <string>

namespace plugin_runtime::testing::continuity {
/** @brief 草稿仅归文档实例所有，换代会丢失尚未保存的修改。 */
struct Document {
    std::string draft;
};
inline const ServiceKey documentKey{"mk.document"};

/** @brief 通过独立消费者读取文档，增强服务的生命周期不传递给编辑器。 */
inline void readDraft(const Context& context)
{
    const auto ref = context.consume<Document>(documentKey).value();
    CHECK(ref.withService([](Document& document) { CHECK(!document.draft.empty()); }).hasValue());
}

/** @brief 持有初始文档和导出器的上下文与服务引用，跨越整个增强功能启停窗口。 */
struct DocumentWork {
    Context editor;
    Context exporter;
    ServiceRef<Document> original;
    Promise<void> finish;
    Task<void> job;
    std::string expected;

    /** @brief 在增强服务缺席时创建文档并启动导出，调用方负责驱动所属调度器。 */
    template <class Wait> static DocumentWork start(Kernel& kernel, Wait wait)
    {
        const auto source = kernel.registerPlugin("mk.editor", [](Context context) {
            context.provide(documentKey, std::make_shared<Document>()).value();
            return completedTask();
        }, {}, {ServiceOutput::of<Document>(documentKey)}).value();
        const auto sink = kernel.registerPlugin("mk.exporter", [](Context) {
            return completedTask();
        }, {ServiceRequirement::of<Document>(documentKey)}).value();
        const Context writer = wait(kernel.mount(source).value().whenActiveAfter())->value();
        const Context reader = wait(kernel.mount(sink).value().whenActiveAfter())->value();
        const auto ref = reader.consume<Document>(documentKey).value();
        ref.withService([](Document& document) { document.draft = "unsaved"; }).value();
        Promise<void> completion;
        const auto pending = ref.invoke([completion](Document&) { return completion.task(); });
        CHECK(!pending.isReady());
        return {writer, reader, ref, completion, pending, "unsaved"};
    }

    /** @brief 原始 Context 只对同一实例同一代有效，每次修改前核对之前的全部草稿。 */
    void edit()
    {
        CHECK(editor.identity().hasValue() && exporter.identity().hasValue());
        CHECK(!job.isReady());
        CHECK(original.withService([&](Document& document) {
            CHECK(document.draft == expected);
            document.draft += '+';
        }).hasValue());
        expected += '+';
    }
};
} // namespace plugin_runtime::testing::continuity
