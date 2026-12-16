/** @file fixture.cpp
 * @brief 记录真实 DLL 的激活顺序，允许验证恢复时确实重新进入旧工厂。
 */
#include <plugin_runtime/module/qt_plugin.hpp>
#include <QCoreApplication>
#include <QVariant>

using namespace plugin_runtime;

/** @brief 与工作台普通根实例一样不发布服务，不创建子树。 */
class LiveInstance final : public QObject, public module::IQtInstanceV1 {
    Q_OBJECT
    Q_INTERFACES(plugin_runtime::module::IQtInstanceV1)
public:
    /** @brief 在临时进程的应用对象上只存版本值，第三代在候选激活时主动失败。 */
    Task<void> activate(Context) override
    {
        auto* app = QCoreApplication::instance();
        constexpr auto key = "loom.test.live.activations";
        app->setProperty(key, app->property(key).toString() + QString::number(LIVE_VERSION));
        if constexpr (LIVE_VERSION == 3)
            return failedTask(makeError(ErrorCode::ActivationFailed, "fixture C rejected activation"));
        else
            return completedTask();
    }
};

/** @brief 工厂只接受编译时写入模块清单的唯一插件身份。 */
class LiveFactory final : public QObject, public module::IQtPluginV1 {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.pluginruntime.IQtPluginV1/1.0" FILE "plugin_runtime_plugin_metadata.json")
    Q_INTERFACES(plugin_runtime::module::IQtPluginV1)
public:
    /** @brief 与包内清单使用同一身份。 */
    QStringList pluginIds() const override { return {QStringLiteral(PLUGIN_RUNTIME_QT_UI_PLUGIN_ID)}; }
    /** @brief 每次激活创建独立对象，交给宿主管理。 */
    QObject* create(const QString& id) override
    {
        return id == QStringLiteral(PLUGIN_RUNTIME_QT_UI_PLUGIN_ID) ? new LiveInstance : nullptr;
    }
};

#include "fixture.moc"
