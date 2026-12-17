/** @file qt_module.hpp
 * @brief Qt 模块映像与 loader root 的进程驻留装载；不授予业务对象或页面能力。
 */
#pragma once
#include <plugin_runtime/instance.hpp>
#include <plugin_runtime/module/manager.hpp>
class QString;
class QStringList;
namespace plugin_runtime::qt {
class QtScheduler;
}
namespace plugin_runtime::module {
/** @brief 应用 owner 上重新固定来源并复用进程目录；错误装载保守驻留。
 * root 归 QPluginLoader，不能手动删除。仅装载 root，不据此标记业务可用；
 * 业务工厂由 qtRuntime 显式协商，不调用 unload。
 */
Result<ModuleLoadReport> loadQtModule(const std::string& pluginRoot, const std::string& manifestPath,
                                      PreflightLimits limits = {});
/** @brief 对当前 Qt 代显式暂存另一份产物；root 仍归 loader，不切换业务或卸载旧代。 */
Result<ModuleLoadReport> stageQtModule(const std::string& pluginRoot, const std::string& manifestPath,
                                       GenerationId predecessor, PreflightLimits limits = {});
/** @brief 宿主冻结的同工具链插件契约；不允许 DLL 在创建时扩张依赖或输出声明。 */
struct QtPlugin {
    std::string id;
    std::vector<ServiceRequirement> dependencies;
    std::vector<ServiceOutput> outputs;
    bool useFactoryServices = false;
    /** @brief 显式允许普通工作区工厂在协商期声明服务。未实现声明接口的工厂没有服务。 */
    static QtPlugin declared(std::string id) { return {std::move(id), {}, {}, true}; }
};
/** @brief 显式协商真实工厂并创建宿主 Runtime；每次 epoch 激活都创建独立业务 QObject。
 * Runtime 及其 Core 实例须使用该 QtScheduler；root 始终驻留，错误清理保留对象和租约。
 */
Result<Runtime> qtRuntime(GenerationId generation, QtPlugin plugin, std::shared_ptr<qt::QtScheduler> scheduler);
/** @brief 查询已协商工厂上的可选接口。不装载映像，也不执行插件代码。 */
Result<bool> supportsQtPluginDataUninstall(GenerationId generation, const QString& pluginId);
/** @brief 在应用 owner 调用可选接口，仅接受当前驻留代，且全部业务对象均已退役。 */
Result<void> deleteQtPluginLocalData(GenerationId generation, const QString& pluginId, const QStringList& configurations);
} // namespace plugin_runtime::module
