/** @brief 三代共用同一服务契约，由实际装载的 DLL 返回版本。 */
#include <QObject>
#include <QTimer>
#include <memory>
#include <plugin_runtime/module/qt_plugin.hpp>

using namespace plugin_runtime;

class LifecycleInstance final : public QObject, public module::IQtInstanceV1 {
    Q_OBJECT
    Q_INTERFACES(plugin_runtime::module::IQtInstanceV1)
public:
    Task<void> activate(Context context) override
    {
        if constexpr (MK_VERSION == 2) {
            if (context.config() == R"({"mode":"fail-b"})")
                return failedTask(makeError(ErrorCode::ActivationFailed, "candidate B rejected activation"));
        }
        const auto output = context.provide<int>({"mk.version"}, std::make_shared<int>(MK_VERSION));
        if (!output.hasValue())
            return failedTask(output.error());
        if constexpr (MK_VERSION == 2) {
            // Give the unrelated timer a measurable interval while replacement is still Building.
            Promise<void> gate;
            QTimer::singleShot(35, this, [gate] { gate.resolve(); });
            return gate.task();
        }
        return completedTask();
    }
};

class LifecycleFactory final : public QObject, public module::IQtPluginV1 {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.pluginruntime.IQtPluginV1/1.0" FILE "plugin_runtime_plugin_metadata.json")
    Q_INTERFACES(plugin_runtime::module::IQtPluginV1)
public:
    QStringList pluginIds() const override { return {QStringLiteral(PLUGIN_RUNTIME_QT_UI_PLUGIN_ID)}; }
    QObject* create(const QString& id) override
    {
        return id == QStringLiteral(PLUGIN_RUNTIME_QT_UI_PLUGIN_ID) ? new LifecycleInstance : nullptr;
    }
};

#include "mk_plugin.moc"
