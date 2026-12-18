/** @file negotiation.c
 * @brief 复用真实 C 夹具的生命周期和计数器，只改变业务表协商结果。
 */
#include <plugin_runtime_abi/plugin.h>

/** @brief 外部工程将原夹具查询入口改名，保留原有的容量检查。 */
PluginRuntimeStatus PLUGIN_RUNTIME_CALL fixture_business_query(uint32_t major, const PluginRuntimeHostV1* host,
                                                              PluginRuntimePluginApiV1* output);

/** @brief 仅在完整写入 V1 前缀后改变契约，不越过调用方给出的可写容量。 */
PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_query_v1(
    uint32_t major, const PluginRuntimeHostV1* host, PluginRuntimePluginApiV1* output)
{
    const PluginRuntimeStatus status = fixture_business_query(major, host, output);
    if (status != PLUGIN_RUNTIME_OK)
        return status;
#if defined(SDK_CASE_base)
    output->capabilities = 0;
    output->dispatch = 0;
    output->invoke_service = 0;
    output->request_cleanup = 0;
#elif defined(SDK_CASE_prefix)
    ++output->header.abi_minor;
    output->header.struct_size += UINT32_C(16);
    output->required_host_capabilities = PLUGIN_RUNTIME_CAP_SERVICES | PLUGIN_RUNTIME_CAP_EFFECTS;
#elif defined(SDK_CASE_major)
    ++output->header.abi_major;
#elif defined(SDK_CASE_short_table)
    --output->header.struct_size;
#elif defined(SDK_CASE_required)
    output->required_host_capabilities = UINT64_C(1) << 63;
#else
#error "Missing ABI case"
#endif
    return PLUGIN_RUNTIME_OK;
}
