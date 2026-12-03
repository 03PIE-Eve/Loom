/** @file reporter.cpp
 * @brief 异步读取计数服务，提供报告并在旧绑定清理期间再次读取。
 */
#include "support.hpp"

namespace {
using namespace example;
constexpr char moduleId[] = "org.pluginruntime.example.reporter", pluginId[] = "example.reporter";
PluginRuntimeStatus PLUGIN_RUNTIME_CALL createReporter(PluginRuntimeHandle context, PluginRuntimeBytesV1 plugin, PluginRuntimeBytesV1 config,
                                        PluginRuntimeHandle* output) noexcept
{
    return create(context, plugin, config, output, pluginId, "{\"failStart\":true}");
}
PluginRuntimeStatus readCounter(Instance& value, PluginRuntimeRequestId request) noexcept
{
    const PluginRuntimeServiceKeyV1 key{bytes("example.counter"), 1, 0, 1};
    const auto status =
        host->service_invoke(value.context, &key, 1, bytes("[\"next\"]"), bytes("next"), bytes("{}"), &value.outgoing);
    if (status == PLUGIN_RUNTIME_PENDING)
        value.pending = request;
    return status;
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL start(PluginRuntimeHandle id, PluginRuntimeRequestId request) noexcept
{
    auto* value = find(id);
    if (!value || !request || value->started)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    if (value->fail)
        return PLUGIN_RUNTIME_E_FAILED;
    value->started = true;
    const auto published = publish(*value, "example.report", "[\"read\"]");
    return published == PLUGIN_RUNTIME_OK ? readCounter(*value, request) : published;
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL ack(PluginRuntimeHandle id, PluginRuntimeRequestId request, PluginRuntimeStatus status,
                             PluginRuntimeBytesV1 result) noexcept
{
    auto* value = find(id);
    if (!value || !request || request != value->outgoing || !value->pending)
        return PLUGIN_RUNTIME_E_NOT_FOUND;
    const auto pending = value->pending;
    value->outgoing = value->pending = 0;
    if (status == PLUGIN_RUNTIME_OK) {
        if (result.size > value->result.size() || (result.size && !result.data))
            status = PLUGIN_RUNTIME_E_LIMIT;
        else {
            value->size = static_cast<std::size_t>(result.size);
            if (value->size)
                std::memcpy(value->result.data(), result.data, value->size);
            status = value->cleanup ? log(*value, "cleanup result ", result) : log(*value, "start result ", result);
        }
    }
    if (value->cleanup && status == PLUGIN_RUNTIME_OK)
        value->effect = value->binding = 0;
    // Complete the host's original start/cleanup request, never the host-operation ACK itself.
    return host->complete(value->context, pending, status, {});
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL cleanup(PluginRuntimeHandle id, PluginRuntimeHandle effect, PluginRuntimeHandle callback,
                                 PluginRuntimeRequestId request) noexcept
{
    auto* value = find(id);
    if (!value || !effect || effect != value->effect || callback != 1 || !request || value->pending)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    value->cleanup = true;
    return readCounter(*value, request);
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL invoke(PluginRuntimeHandle id, PluginRuntimeHandle token, PluginRuntimeBytesV1 method, PluginRuntimeBytesV1 payload,
                                PluginRuntimeRequestId request) noexcept
{
    auto* value = find(id);
    if (!value || !value->started || token != 1 || !request || !equals(payload, "{}"))
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    if (!equals(method, "read"))
        return PLUGIN_RUNTIME_E_NOT_FOUND;
    return host->complete(value->context, request, PLUGIN_RUNTIME_OK,
                          {reinterpret_cast<const uint8_t*>(value->result.data()), value->size}) == PLUGIN_RUNTIME_OK
               ? PLUGIN_RUNTIME_PENDING
               : PLUGIN_RUNTIME_E_FAILED;
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL cancel(PluginRuntimeHandle id, PluginRuntimeRequestId request) noexcept
{
    auto* value = find(id);
    return value && value->pending == request && value->outgoing ? host->request_cancel(value->context, value->outgoing)
                                                                 : PLUGIN_RUNTIME_E_NOT_FOUND;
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
    result.create = createReporter;
    result.start = start;
    result.request_stop = example::stop;
    result.destroy = example::destroy;
    result.cancel_request = cancel;
    result.request_complete = ack;
    result.invoke_service = invoke;
    result.request_cleanup = cleanup;
    return example::negotiate(abi, input, output, moduleId, pluginId, result);
}
