/** @file fixture.cpp
 * @brief 使用公开 SDK 构造一个仅接受本包插件标识的声明式工厂。
 */
#include "fixture.hpp"

using namespace plugin_runtime;

/** @brief 业务对象与工厂根对象分离，由宿主等待服务退役后销毁。 */
class SampleInstance final : public QObject, public module::IQtInstanceV1 {
    Q_OBJECT
    Q_INTERFACES(plugin_runtime::module::IQtInstanceV1)
public:
    /** @brief 将激活结果原样交还宿主。 */
    Task<void> activate(Context context) override { return sample::activate(std::move(context)); }
};

/** @brief 加载时声明契约，不在工厂根对象上保存业务状态。 */
class SampleFactory final : public QObject, public module::IQtPluginV1, public module::IQtServicePluginV1 {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.pluginruntime.IQtPluginV1/1.0" FILE "plugin_runtime_plugin_metadata.json")
    Q_INTERFACES(plugin_runtime::module::IQtPluginV1 plugin_runtime::module::IQtServicePluginV1)
public:
    /** @brief 与包内清单使用同一身份。 */
    QStringList pluginIds() const override { return {QStringLiteral(PLUGIN_RUNTIME_QT_UI_PLUGIN_ID)}; }
    /** @brief 协商与激活使用同一个插件标识。 */
    module::QtServices services(const QString& id) const override
    {
        return pluginIds().contains(id) ? sample::services() : module::QtServices{};
    }
    /** @brief 每次激活创建独立对象。 */
    QObject* create(const QString& id) override { return pluginIds().contains(id) ? new SampleInstance : nullptr; }
};

#include "fixture.moc"
