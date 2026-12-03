#include "contribution_backend_p.hpp"
#include "desktop_contract.hpp"
#include <plugin_runtime/module/qt_plugin.hpp>
#include <QCloseEvent>
#include <QVariant>
#include <QWidget>

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::ui;
using namespace plugin_runtime::workbench;

class Window final : public QWidget {
public:
    std::function<void()> onClose;
protected:
    void closeEvent(QCloseEvent* event) override
    {
        event->ignore();
        if (onClose) onClose();
    }
};

class Desktop final : public DesktopView, public ui::detail::OutputEndpoint {
public:
    Desktop()
    {
        window.setObjectName("WorkshopDesktop");
        window.resize(640, 480);
    }

    Result<void> show() override { window.show(); return Result<void>::success(); }
    bool isVisible() const override { return window.isVisible(); }
    Result<void> cancelCloseRequest() override { return Result<void>::success(); }
    Result<void> onCloseRequested(std::function<void()> callback) override
    { window.onClose = std::move(callback); return Result<void>::success(); }
    Result<void> refresh() override { return Result<void>::success(); }
    std::shared_ptr<DiagnosticsService> diagnostics() const override { return {}; }
    std::shared_ptr<UiPagesService> pages() const override { return pageService; }
    std::shared_ptr<OutputService> output() const override { return outputFacade; }
    Result<void> showOutputEvent(std::uint64_t, QWidget*) override { return Result<void>::success(); }
    Result<void> bindWorkspace(const std::shared_ptr<Kernel>&, const std::shared_ptr<loader::ConfigurationSession>&,
                               std::string, std::vector<RuntimeId>) override { return Result<void>::success(); }

    Result<std::uint64_t> writeOutput(const Context&, std::string, std::string, OutputLevel) override
    { return Result<std::uint64_t>::success(++sequence); }
    Result<std::vector<OutputEntry>> outputSnapshot() override
    { return Result<std::vector<OutputEntry>>::success({}); }

    Window window;
    std::shared_ptr<UiPagesService> pageService;
    std::shared_ptr<OutputService> outputFacade;
private:
    std::uint64_t sequence = 0;
};
}

class DesktopInstance final : public QObject, public module::IQtInstanceV1 {
    Q_OBJECT
    Q_INTERFACES(plugin_runtime::module::IQtInstanceV1)
public:
    Task<void> activate(Context context) override
    {
        using ui::detail::ContributionServices;
        auto bootstrap = context.consume<DesktopBootstrap>({desktopBootstrapKey});
        if (!bootstrap.hasValue()) return failedTask(bootstrap.error());
        auto desktop = std::make_shared<Desktop>();
        desktop->pageService = ContributionServices::create<UiPagesService>(std::weak_ptr<ui::detail::PagesEndpoint>{});
        desktop->outputFacade = ContributionServices::create<OutputService>(std::weak_ptr<ui::detail::OutputEndpoint>(desktop));
        auto cleanup = context.onCleanup([desktop](CleanupContext) {
            desktop->window.hide();
            desktop->window.onClose = {};
            return completedTask();
        });
        if (!cleanup.hasValue()) return failedTask(cleanup.error());
        auto pages = context.provide({pagesService}, desktop->pageService);
        if (!pages.hasValue()) return failedTask(pages.error());
        auto commands = context.provide({commandsService},
            ContributionServices::create<CommandService>(std::weak_ptr<ui::detail::CommandsEndpoint>{}));
        if (!commands.hasValue()) return failedTask(commands.error());
        auto output = context.provide({outputService}, desktop->outputFacade);
        if (!output.hasValue()) return failedTask(output.error());
        auto notifications = context.provide({notificationsService},
            ContributionServices::create<NotificationService>(std::weak_ptr<ui::detail::NotificationsEndpoint>{}));
        if (!notifications.hasValue()) return failedTask(notifications.error());
        auto exposed = bootstrap.value().withService([&](auto& host) {
            desktop->window.setProperty("WorkspaceLabel", host.workspaceLabel);
            host.window = desktop;
        });
        return exposed.hasValue() ? completedTask() : failedTask(exposed.error());
    }
};

class DesktopFactory final : public QObject, public module::IQtPluginV1 {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.pluginruntime.IQtPluginV1/1.0" FILE "plugin_runtime_plugin_metadata.json")
    Q_INTERFACES(plugin_runtime::module::IQtPluginV1)
public:
    QStringList pluginIds() const override { return {QStringLiteral(PLUGIN_RUNTIME_QT_UI_PLUGIN_ID)}; }
    QObject* create(const QString& id) override
    { return id == QStringLiteral(PLUGIN_RUNTIME_QT_UI_PLUGIN_ID) ? new DesktopInstance : nullptr; }
};

#include "plugin.moc"
