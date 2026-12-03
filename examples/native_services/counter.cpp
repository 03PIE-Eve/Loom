/** @file counter.cpp
 * @brief 每实例独立的计数服务；业务只使用 C ABI 值，代码默认驻留。
 */
#include "support.hpp"
#include <charconv>
#if PLUGIN_RUNTIME_EXAMPLE_COUNTER_STATE
#include "counter_state.hpp"
#endif

namespace {
using namespace example;
constexpr char moduleId[] = "org.pluginruntime.example.counter", pluginId[] = "example.counter";
PluginRuntimeStatus PLUGIN_RUNTIME_CALL createCounter(PluginRuntimeHandle context, PluginRuntimeBytesV1 plugin, PluginRuntimeBytesV1 config,
                                       PluginRuntimeHandle* output) noexcept
{
    return create(context, plugin, config, output, pluginId, "{\"failCleanup\":true}");
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL start(PluginRuntimeHandle id, PluginRuntimeRequestId request) noexcept
{
    auto* value = find(id);
    if (!value || !request || value->started)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
#if PLUGIN_RUNTIME_EXAMPLE_COUNTER_STATE
    value->startedOnce = true;
#endif
    value->started = true;
    return publish(*value, "example.counter", "[\"next\"]");
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL invoke(PluginRuntimeHandle id, PluginRuntimeHandle token, PluginRuntimeBytesV1 method, PluginRuntimeBytesV1 payload,
                                PluginRuntimeRequestId request) noexcept
{
    auto* value = find(id);
    if (!value || !value->started || token != 1 || !request || !equals(payload, "{}"))
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    if (!equals(method, "next"))
        return PLUGIN_RUNTIME_E_NOT_FOUND;
    if (value->counter == std::numeric_limits<std::uint64_t>::max())
        return PLUGIN_RUNTIME_E_LIMIT;
    std::array<char, 64> result{};
    std::memcpy(result.data(), "{\"value\":", 9);
    auto converted = std::to_chars(result.data() + 9, result.data() + result.size() - 1, ++value->counter);
    if (converted.ec != std::errc{})
        return PLUGIN_RUNTIME_E_FAILED;
    *converted.ptr++ = '}';
    const auto accepted = host->complete(
        value->context, request, PLUGIN_RUNTIME_OK,
        {reinterpret_cast<const uint8_t*>(result.data()), static_cast<std::uint64_t>(converted.ptr - result.data())});
    return accepted == PLUGIN_RUNTIME_OK ? PLUGIN_RUNTIME_PENDING : PLUGIN_RUNTIME_E_FAILED;
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL cleanup(PluginRuntimeHandle id, PluginRuntimeHandle effect, PluginRuntimeHandle callback,
                                 PluginRuntimeRequestId request) noexcept
{
    auto* value = find(id);
    if (!value || effect != value->effect || callback != 1 || !request)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    if (value->fail)
        return PLUGIN_RUNTIME_E_FAILED;
    value->effect = value->binding = 0;
    return PLUGIN_RUNTIME_OK;
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL cancel(PluginRuntimeHandle, PluginRuntimeRequestId) noexcept
{
    return PLUGIN_RUNTIME_E_NOT_FOUND;
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL ack(PluginRuntimeHandle, PluginRuntimeRequestId, PluginRuntimeStatus, PluginRuntimeBytesV1) noexcept
{
    return PLUGIN_RUNTIME_E_NOT_FOUND;
}
} // namespace
extern "C" PLUGIN_RUNTIME_QUERY_EXPORT PluginRuntimeQueryStatus PLUGIN_RUNTIME_QUERY_CALL
plugin_runtime_module_query_v1(const PluginRuntimeModuleQueryV1* request, PluginRuntimeModuleDescriptorV1* output)
{
    return example::discover(request, output, moduleId, pluginId);
}
extern "C" PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_query_v1(std::uint32_t abi, const PluginRuntimeHostV1* input,
                                                                  PluginRuntimePluginApiV1* output)
{
    PluginRuntimePluginApiV1 result{};
    result.create = createCounter;
    result.start = start;
    result.request_stop = example::stop;
    result.destroy = example::destroy;
    result.cancel_request = cancel;
    result.request_complete = ack;
    result.invoke_service = invoke;
    result.request_cleanup = cleanup;
    return example::negotiate(abi, input, output, moduleId, pluginId, result);
}
#if PLUGIN_RUNTIME_EXAMPLE_COUNTER_STATE
extern "C" PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_query_state_v1(std::uint32_t abi, PluginRuntimeStateApiV1* output)
{
    return example::counter_state::query(abi, output);
}
#endif
