/** @file module_throw.cpp
 * @brief 故意违反禁止异常跨边界的约束，验证宿主防御及失败驻留。
 */
#include <plugin_runtime_abi/module_query.h>
static int queries;
extern "C" __declspec(dllexport) int __cdecl plugin_runtime_fixture_queries()
{
    return queries;
}
PluginRuntimeQueryStatus PLUGIN_RUNTIME_QUERY_CALL plugin_runtime_module_query_v1(const PluginRuntimeModuleQueryV1* request,
                                                           PluginRuntimeModuleDescriptorV1* output)
{
    (void)request;
    (void)output;
    ++queries;
    throw 42;
}
