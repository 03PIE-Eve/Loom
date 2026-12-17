/** @file qt_plugin.hpp
 * @brief 仅限已核对工具链的 Qt C++ 工厂契约；不属于业务 C ABI。
 */
#pragma once
#if defined(_MSC_VER) && !defined(_DLL)
#error "PluginRuntime Qt plugin SDK requires the dynamic MSVC CRT (/MD or /MDd)"
#endif
#include <QStringList>
#include <QtPlugin>
#include <plugin_runtime/build_info.hpp>
#include <plugin_runtime/instance.hpp>
class QObject;
namespace plugin_runtime::module {
/** @brief 每次激活的独立业务 QObject 实现此接口。
 * 所有异步任务/页面/连接/工作线程须登记到 context，并在其清理屏障内真正释放。
 * 宿主等待本代资源及服务对象退役后，通过 QObjectResource 完整删除业务对象。
 * 不得外部删除、迁移、重新设置 parent，或让未托管回调使用该对象。
 */
class IQtInstanceV1 {
public:
    virtual ~IQtInstanceV1() = default;
    virtual Task<void> activate(Context context) = 0;
};
/** @brief loader root 仅充当工厂。create 转移一个全新、无 parent、应用线程的 QObject。
 * 不得返回 root 或其他活动业务对象；nullptr 表示本次创建被正常拒绝。
 * 宿主不重入 create，忙碌创建可在静止后重试；创建中失活的对象只清理、不调用 activate。
 * root 的寿命由 QPluginLoader 管理，业务实例不能删除 root。
 */
class IQtPluginV1 {
public:
    virtual ~IQtPluginV1() = default;
    /** @brief 必须在 DLL 的虚调用中取得其实际 Core 身份；使用 SDK 默认实现。 */
    virtual const void* coreRuntimeIdentity() const noexcept { return plugin_runtime::coreRuntimeIdentity(); }
    virtual QStringList pluginIds() const = 0;
    virtual QObject* create(const QString& pluginId) = 0;
};

/** @brief 插件在创建实例前声明的类型化服务。每个插件最多各 128 个依赖和输出。 */
struct QtServices {
    std::vector<ServiceRequirement> dependencies;
    std::vector<ServiceOutput> outputs;
};

/** @brief 普通工作区包可在工厂根对象实现此接口。每代协商一次，同代所有实例共享声明。
 * 仅返回指定插件的静态契约，不创建实例、不访问服务或处理事件。宿主固定的角色契约不接受覆盖。
 */
class IQtServicePluginV1 {
public:
    /** @brief 所有权属于加载器管理的根对象。 */
    virtual ~IQtServicePluginV1() = default;
    /** @brief 返回该插件的全部强依赖与托管输出。 */
    virtual QtServices services(const QString& pluginId) const = 0;
};

/** @brief 可选工厂接口。仅在显式彻底卸载时，且宿主已停止该插件实例后调用。
 * 配置是已审阅工作区实例的只读 JSON 对象。方法须同步且可安全重试，只处理插件
 * 自有的数据。不得创建实例、处理事件循环、删除/转移 root 或保留借用的参数。
 * 找不到已清理的数据是成功。遇到无法安全归属或仍在使用的数据时应返回失败。
 */
class IQtPluginDataUninstallV1 {
public:
    virtual ~IQtPluginDataUninstallV1() = default;
    virtual plugin_runtime::Result<void> deleteLocalData(const QString& pluginId, const QStringList& configurations) = 0;
};
} // namespace plugin_runtime::module
Q_DECLARE_INTERFACE(plugin_runtime::module::IQtServicePluginV1, "org.pluginruntime.IQtServicePluginV1/1.0")
Q_DECLARE_INTERFACE(plugin_runtime::module::IQtPluginDataUninstallV1, "org.pluginruntime.IQtPluginDataUninstallV1/1.0")
Q_DECLARE_INTERFACE(plugin_runtime::module::IQtPluginV1, "org.pluginruntime.IQtPluginV1/1.0")
Q_DECLARE_INTERFACE(plugin_runtime::module::IQtInstanceV1, "org.pluginruntime.IQtInstanceV1/1.0")
