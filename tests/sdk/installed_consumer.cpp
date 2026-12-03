/** @file installed_consumer.cpp
 * @brief 使用真实宿主启动外部 SDK 模块，检查工作区配置经保存和重开后的内容。
 */
#include "workbench.hpp"
#include "../workbench_test_session.hpp"
#include <QAbstractButton>
#include <QApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QLabel>
#include <QStandardPaths>
#include <QTest>
#include <algorithm>
#include <iostream>

namespace {
/** @brief 保留插件字段与精确整数，让整个工作区规范文本恰好超过 SDK 普通原文限额一字节。 */
std::string savedConfig(const plugin_runtime::loader::ParsedConfiguration& source)
{
    const auto metadataBytes = source.normalizedYaml().size() - source.structure().entries().at("main").config.size();
    const std::string prefix = R"({"custom":{"nested":[true,{"sequence":9007199254740993}]},"dataRoot":"C:/legacy/library","padding":")";
    const std::string suffix = R"("})";
    const auto fileBytes = plugin_runtime::loader::YamlLimits{}.maximumInputBytes + 1;
    return prefix + std::string(fileBytes - metadataBytes - prefix.size() - suffix.size(), 'x') + suffix;
}

bool exampleStatusVisible()
{
    const auto text = QStringLiteral("SDK example active");
    for (auto window : QApplication::topLevelWidgets()) {
        auto bar = window->findChild<QWidget*>("PluginRuntimeStatusBar");
        if (!bar || !bar->isVisible()) continue;
        for (auto label : bar->findChildren<QLabel*>())
            if (label->isVisible() && label->text() == text) return true;
        for (auto button : bar->findChildren<QAbstractButton*>())
            if (button->isVisible() && button->text() == text) return true;
    }
    return false;
}

/** @brief 泵送应用线程的事件，直到条件满足或测试超时。 */
template<class Predicate>
void until(Predicate ready, const char* failure)
{
    QElapsedTimer timer;
    timer.start();
    while (!ready()) {
        if (timer.elapsed() >= 8000)
            throw std::runtime_error(failure);
        QTest::qWait(5);
    }
}

/** @brief 等待异步结果并在失败时保留真实的宿主诊断。 */
template<class T>
auto await(const plugin_runtime::Task<T>& task)
{
    until([&] { return task.isReady(); }, "The workbench task did not settle.");
    auto result = task.tryResult();
    if (!result->hasValue())
        throw std::runtime_error(result->error().message);
    return result;
}

/** @brief 等待宿主释放资源后关闭调度器，检查线程队列和会话均已清空。 */
void close(plugin_runtime::workbench::Workbench& host)
{
    await(host.close());
    host.scheduler->close().value();
    const auto scheduler = host.scheduler->snapshot().value();
    if (host.session || host.kernel || scheduler.open || scheduler.queued || scheduler.callbackErrors)
        throw std::runtime_error("The workbench retained live resources after closing.");
}

/** @brief 应用插件自有配置，并显式保存接受的修订以供下个进程读取。 */
void savePluginConfiguration(plugin_runtime::workbench::Workbench& host, const plugin_runtime::loader::ParsedConfiguration& source)
{
    using namespace plugin_runtime::loader;
    const auto preview = [&](const std::string& config) {
        const auto changed = setEntryConfiguration(source, "main", config).value();
        return host.session->preview(changed.normalizedYaml());
    };
    const auto invalid = preview("[]");
    if (invalid.hasValue() || invalid.error().phase != "loader.schema")
        throw std::runtime_error("The workbench must require an object for external module configuration.");
    if (!preview(R"({"dataRoot":{"relative":["content"]}})").hasValue())
        throw std::runtime_error("The workbench imposed a schema on plugin-owned fields.");
    const auto draft = preview(savedConfig(source)).value();
    const auto accepted = host.session->apply(draft).value();
    const auto result = await(accepted.settled);
    if (result->value().outcome != PlanOutcome::Applied || !result->value().errors.empty())
        throw std::runtime_error("The workbench could not apply the plugin configuration.");
    const auto saved = await(host.session->save(accepted.revision).value());
    if (saved->value().outcome != SaveOutcome::Written)
        throw std::runtime_error("The workbench did not write the plugin configuration.");
}

/** @brief 在真实宿主中验证外部模块及新建或重开的工作区。 */
void verifyInstalledConsumer(const QString& manifest, const QString& workspace, const QString& mode)
{
    plugin_runtime::workbench::Workbench host;
    try {
        await(host.open(manifest, workspace));
        const auto applied = await(host.applyInitial().settled);
        if (applied->value().outcome != plugin_runtime::loader::PlanOutcome::Applied || !applied->value().errors.empty())
            throw std::runtime_error("The workbench could not activate the template module.");
        const bool reopen = mode == "reopen";
        until([&] {
            const auto pages = host.desktop()->pages()->snapshot().value();
            return std::any_of(pages.begin(), pages.end(), [](const auto& page) {
                return page.id == "external-page" && page.widgetAlive && page.navigationPresent;
            });
        }, "The installed SDK template did not contribute its page.");
        host.desktop()->show().value();
        until(exampleStatusVisible, "The installed SDK template did not contribute its status item.");
        const auto session = host.session->snapshot().value();
        const auto& source = session.coordinator.desired->source();
        const auto inventory = host.extensionControls()->list().value();
        const auto plugin = QString::fromStdString(source.structure().entries().at("main").plugin);
        const auto dev = std::find_if(inventory.begin(), inventory.end(), [&](const auto& item) {
            return item.pluginId == plugin;
        });
        if (dev == inventory.end() || dev->id.isEmpty() || dev->instances != 1 ||
            std::find(dev->actions.begin(), dev->actions.end(), plugin_runtime::ui::ExtensionAction::Configure) == dev->actions.end())
            throw std::runtime_error("Home details do not expose the configured development module.");
        if (source.structure().entries().at("main").config != (reopen ? savedConfig(source) : "{}"))
            throw std::runtime_error("Unexpected configuration of the active external module.");
        if (!reopen)
            savePluginConfiguration(host, source);
    } catch (...) {
        try {
            close(host);
        } catch (const std::exception& error) {
            std::cerr << "Cleanup: " << error.what() << '\n';
        }
        throw;
    }
    close(host);
}
} // namespace

/** @brief 每次启动单独加载驻留模块，可在同一工作区验证首次创建或冷启动。 */
int main(int argc, char** argv)
{
    if (const auto status = plugin_runtime::test::isolatedWorkbenchSession(argc, argv)) return *status;
    QApplication application(argc, argv);
    const auto args = application.arguments();
    if (args.size() < 3 || args.size() > 4 ||
        (args.size() == 4 && args[3] != "create" && args[3] != "reopen")) {
        std::cerr << "Usage: plugin_runtime_sdk_consumer_tests module.json workspace [create|reopen]\n";
        return 1;
    }
    QStandardPaths::setTestModeEnabled(true);
    application.setApplicationName("PluginRuntimeSdkConsumer-" + QFileInfo(QFileInfo(args[2]).absolutePath()).fileName());
    try {
        verifyInstalledConsumer(args[1], args[2], args.value(3));
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
