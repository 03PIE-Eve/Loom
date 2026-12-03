/** @file plugin.cpp
 * @brief 通过安装的 SDK 注册页面与可选状态项，均随实例激活代存活。
 */
#include <QLabel>
#include <QVBoxLayout>
#include <QWidget>
#include <plugin_runtime/module/qt_plugin.hpp>
#include <plugin_runtime/ui/pages.hpp>
#include <plugin_runtime/ui/status_bar.hpp>
#include <optional>

/** @brief 每个工厂实例独立登记页面贡献。 */
class ExternalPage final : public QObject, public plugin_runtime::module::IQtInstanceV1 {
    Q_OBJECT
    Q_INTERFACES(plugin_runtime::module::IQtInstanceV1)
public:
    /** @brief 在本代上下文登记页面，并等待宿主完成注册。 */
    plugin_runtime::Task<void> activate(plugin_runtime::Context context) override
    {
        auto pages = context.consume<plugin_runtime::ui::UiPagesService>({"ui.pages"});
        if (!pages.hasValue())
            return plugin_runtime::failedTask(pages.error());
        std::optional<plugin_runtime::Result<plugin_runtime::ui::PageHandle>> page;
        auto access = pages.value().withService([&](plugin_runtime::ui::UiPagesService& service) {
            page.emplace(service.add(context, {"external-page", "External SDK page", "external",
                [] {
                    auto widget = std::make_unique<QWidget>();
                    auto layout = new QVBoxLayout(widget.get());
                    layout->addWidget(new QLabel(QStringLiteral("Built outside the PluginRuntime repository"), widget.get()));
                    return widget;
                }}));
        });
        if (!access.hasValue())
            return plugin_runtime::failedTask(access.error());
        if (!page->hasValue())
            return plugin_runtime::failedTask(page->error());
        const auto status = addStatus(context);
        if (!status.hasValue())
            return plugin_runtime::failedTask(status.error());
        return page->value().ready();
    }

private:
    static plugin_runtime::Result<void> addStatus(const plugin_runtime::Context& context)
    {
        using namespace plugin_runtime;
        using namespace plugin_runtime::ui;
        auto status = context.consume<StatusBarServiceV1>({statusBarServiceKey});
        if (!status.hasValue()) {
            if (status.error().code == ErrorCode::DependencyMissing) return Result<void>::success();
            return Result<void>::failure(status.error());
        }
        std::optional<ErrorInfo> error;
        auto access = status.value().withService([&](StatusBarServiceV1& service) {
            auto item = service.add(context, {"external-status", "External SDK status", StatusBarAlignment::Right, 0,
                {"SDK example active", "The external example is active.", StatusBarIcon::Info, true, std::nullopt}});
            if (!item.hasValue()) error.emplace(item.error());
        });
        return access.hasValue() && error ? Result<void>::failure(*error) : access;
    }
};

/** @brief 由 QPluginLoader 持有的工厂，使用同一目标的清单身份。 */
class ExternalFactory final : public QObject, public plugin_runtime::module::IQtPluginV1 {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.pluginruntime.IQtPluginV1/1.0" FILE "plugin_runtime_plugin_metadata.json")
    Q_INTERFACES(plugin_runtime::module::IQtPluginV1)
public:
    /** @brief 返回由 CMake 的 PLUGIN_ID 传入的公开标识。 */
    QStringList pluginIds() const override { return {QStringLiteral(PLUGIN_RUNTIME_QT_UI_PLUGIN_ID)}; }
    /** @brief 仅为受支持的标识创建无 parent 的新对象，由宿主接管。 */
    QObject* create(const QString& id) override
    {
        return id == QStringLiteral(PLUGIN_RUNTIME_QT_UI_PLUGIN_ID) ? new ExternalPage : nullptr;
    }
};

#include "plugin.moc"
