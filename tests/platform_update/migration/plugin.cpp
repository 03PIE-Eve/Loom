/** @file plugin.cpp
 * @brief 由前一版 SDK 编译的两个原生测试模块，仅通过实例的真实生命周期核验启停。
 */
#include <QObject>
#include <plugin_runtime/module/qt_plugin.hpp>

/** @brief 不访问模型、外部网络或用户数据。 */
class SuiteInstance final : public QObject, public plugin_runtime::module::IQtInstanceV1 {
    Q_OBJECT
    Q_INTERFACES(plugin_runtime::module::IQtInstanceV1)
public:
    /** @brief 成功启动由宿主登记的这一代实例。 */
    plugin_runtime::Task<void> activate(plugin_runtime::Context) override { return plugin_runtime::completedTask(); }
};

/** @brief 依赖生成的元数据区分两个镜像，不接受其他模块的身份。 */
class SuiteFactory final : public QObject, public plugin_runtime::module::IQtPluginV1 {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.pluginruntime.IQtPluginV1/1.0" FILE "plugin_runtime_plugin_metadata.json")
    Q_INTERFACES(plugin_runtime::module::IQtPluginV1)
public:
    /** @brief 返回与清单一致的插件名。 */
    QStringList pluginIds() const override { return {QStringLiteral(PLUGIN_RUNTIME_QT_UI_PLUGIN_ID)}; }
    /** @brief 只把请求的独立实例交给宿主管理。 */
    QObject* create(const QString& id) override
    {
        return id == QStringLiteral(PLUGIN_RUNTIME_QT_UI_PLUGIN_ID) ? new SuiteInstance : nullptr;
    }
};

#include "plugin.moc"
