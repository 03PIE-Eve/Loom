/** @file abi_p.hpp
 * @brief 业务 ABI 的宿主私有校验；不授予 Kernel 能力或管理器的 DLL 指针访问。
 */
#pragma once
#include <plugin_runtime/module/manifest.hpp>
#include <plugin_runtime_abi/plugin.h>

namespace plugin_runtime::module::detail {
/** @brief 元数据已复制；函数指针仍属 DLL，调用者必须持 Call/ModuleLease 及有效 HostTable。
 * 此私有结果不注册 Runtime、不拥有原生映射，也不证明请求/资源已经静止。
 */
struct BusinessApi {
    PluginRuntimePluginApiV1 table;
    std::string moduleId;
    std::string moduleVersion;
    std::vector<std::string> plugins;
};
Result<void> validateHostApi(const PluginRuntimeHostV1& host);
Result<BusinessApi> queryBusiness(PluginRuntimeQueryFnV1 query, const PluginRuntimeHostV1& host, const ModuleManifest& manifest);
} // namespace plugin_runtime::module::detail
