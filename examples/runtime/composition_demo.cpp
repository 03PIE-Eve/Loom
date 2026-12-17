/** @file composition_demo.cpp
 * @brief 在独立消费工程中验证必需存储、可选导出和异步撤销。仅测试入口负责驱动队列。
 */
#include <plugin_runtime/composition.hpp>
#include <plugin_runtime/testing/fixture.hpp>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

using namespace plugin_runtime;

namespace {
/** @brief 草稿属于编辑器，导出插件的离开不能清空草稿。 */
struct Editor {
    std::string draft;
    std::optional<ServiceRef<int>> exporter;
};

/** @brief 启动普通插件，输入来自已提交的租约，公开输出前先创建可选能力。 */
Runtime editorPlugin(Task<void> flushed)
{
    return definePlugin({ServiceOutput::of<Editor>({"editor"})},
        [flushed](Context ctx, ServiceRef<std::string> storage) {
            auto cleanup = ctx.onCleanup([flushed](CleanupContext) { return flushed; }, "save draft");
            if (!cleanup.hasValue()) return failedTask(cleanup.error());
            auto editor = std::make_shared<Editor>();
            auto read = storage.withService([&](const std::string& text) { editor->draft = text; });
            if (!read.hasValue()) return failedTask(read.error());
            auto feature = observeService<int>(ctx, {"exporter"}, [editor](auto ref) {
                editor->exporter = std::move(ref);
            });
            if (!feature.hasValue()) return failedTask(feature.error());
            auto output = ctx.provide({"editor"}, editor);
            return output.hasValue() ? completedTask() : failedTask(output.error());
        }, ServiceInput<std::string>{{"storage"}});
}
} // namespace

/** @brief 在同一编辑器代验证增强接入与撤销，最终等待所有清理。 */
int main()
{
    try {
        testing::Fixture app;
        const auto storage = app.publish({"storage"}, std::make_shared<std::string>("draft")).value();
        Promise<void> save;
        auto plugin = app.kernel.registerRuntime("editor", editorPlugin(save.task())).value();
        auto instance = app.kernel.mount(plugin).value();
        app.drain().value();
        const auto epoch = instance.snapshot().value().epoch;
        auto ref = app.kernel.services().find<Editor>({"editor"}).value();
        const auto expect = [&](bool enabled) {
            ref.withService([&](Editor& editor) {
                if (editor.draft != "draft" || editor.exporter.has_value() != enabled)
                    throw std::runtime_error("unexpected draft or exporter");
            }).value();
            if (instance.snapshot().value().epoch != epoch) throw std::runtime_error("editor restarted");
        };
        expect(false);
        const auto exporter = app.publish({"exporter"}, std::make_shared<int>(1)).value();
        app.drain().value();
        expect(true);
        app.withdraw(exporter).value();
        expect(false);
        const auto replacement = app.publish({"exporter"}, std::make_shared<int>(2)).value();
        app.drain().value();
        expect(true);
        auto stopped = instance.stop();
        app.drain().value();
        if (stopped.isReady()) throw std::runtime_error("editor stopped before draft was saved");
        save.resolve();
        app.drain().value();
        if (!stopped.isReady() || !stopped.tryResult()->value().quiescent)
            throw std::runtime_error("editor cleanup incomplete");
        app.withdraw(replacement).value();
        app.withdraw(storage).value();
        app.finish().value();
        std::cout << "Editor epoch " << epoch << ": exporter off/on/off/on, draft preserved\n";
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
