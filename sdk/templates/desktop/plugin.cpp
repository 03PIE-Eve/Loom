/** @file plugin.cpp
 * @brief A layout extension contributes the window and toolbar around the current desktop's workbench.
 */
#include <plugin_runtime/desktop/layout.hpp>
#include <plugin_runtime/module/qt_plugin.hpp>
#include <QAction>
#include <QMainWindow>
#include <QToolBar>
#include <QVBoxLayout>

class Workshop final : public QObject, public plugin_runtime::module::IQtInstanceV1 {
    Q_OBJECT
    Q_INTERFACES(plugin_runtime::module::IQtInstanceV1)
public:
    plugin_runtime::Task<void> activate(plugin_runtime::Context context) override
    {
        using namespace plugin_runtime::desktop;
        auto service = context.consume<LayoutServiceV1>({layoutService});
        if (!service.hasValue()) return plugin_runtime::failedTask(service.error());
        auto root = std::make_unique<QMainWindow>();
        root->setObjectName("WorkshopDesktop");
        root->setWindowTitle("Workshop Desktop");
        root->resize(1120, 760);
        auto toolbar = root->addToolBar("Workbench");
        toolbar->setMovable(false);
        const auto navigation = [&](const QString& title, Action route) {
            auto item = toolbar->addAction(title);
            connect(item, &QAction::triggered, root.get(), [context, ref = service.value(), route] {
                (void)ref.withService([&](LayoutServiceV1& layout) { (void)layout.invoke(context, route); });
            });
        };
        navigation(tr("Home"), Action::Home);
        navigation(tr("Extensions"), Action::Extensions);
        navigation(tr("Output"), Action::Output);
        navigation(tr("Commands"), Action::Commands);
        navigation(tr("Notifications"), Action::Notifications);
        navigation(tr("Settings"), Action::Settings);
        auto workspace = new QWidget(root.get());
        auto contents = new QVBoxLayout(workspace);
        contents->setContentsMargins(0, 0, 0, 0);
        root->setCentralWidget(workspace);
        std::optional<plugin_runtime::Result<void>> attached;
        auto used = service.value().withService([&](LayoutServiceV1& layout) {
            attached.emplace(layout.attach(context, {std::move(root), workspace}));
        });
        if (!used.hasValue()) return plugin_runtime::failedTask(used.error());
        return attached->hasValue() ? plugin_runtime::completedTask() : plugin_runtime::failedTask(attached->error());
    }
};

class Factory final : public QObject, public plugin_runtime::module::IQtPluginV1 {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.pluginruntime.IQtPluginV1/1.0" FILE "plugin_runtime_plugin_metadata.json")
    Q_INTERFACES(plugin_runtime::module::IQtPluginV1)
public:
    QStringList pluginIds() const override { return {QStringLiteral(PLUGIN_RUNTIME_QT_UI_PLUGIN_ID)}; }
    QObject* create(const QString& id) override
    { return id == QStringLiteral(PLUGIN_RUNTIME_QT_UI_PLUGIN_ID) ? new Workshop : nullptr; }
};
#include "plugin.moc"
