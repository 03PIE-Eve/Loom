/** @file lifecycle_fixture.cpp
 * @brief S06/S07 专用真实 DLL；控制导出仅用于夹具，不加入业务示例或 SDK。
 */
#include <array>
#include <plugin_runtime_abi/plugin.h>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>

namespace {
const PluginRuntimeHostV1* host = nullptr;
PluginRuntimeHandle context = 0, effect = 0;
PluginRuntimeRequestId pendingStop = 0, outgoing = 0;
bool alive = false, started = false, asynchronousStop = false, failCleanup = false, cancelled = false;
unsigned queries = 0, bodies = 0, destructors = 0, acks = 0, stops = 0, cancels = 0, destroys = 0, cleanups = 0;
PluginRuntimeStatus ackStatus = PLUGIN_RUNTIME_E_FAILED;
std::function<void()> callback;
template <std::size_t N> PluginRuntimeBytesV1 bytes(const char (&value)[N]) noexcept
{
    return {reinterpret_cast<const uint8_t*>(value), N - 1};
}
bool equals(PluginRuntimeBytesV1 value, const char* expected) noexcept
{
    const auto size = std::strlen(expected);
    return value.size == size && value.data && std::memcmp(value.data, expected, size) == 0;
}
struct Capture {
    explicit Capture(PluginRuntimeHandle value) : context(value) {}
    PluginRuntimeHandle context;
    ~Capture()
    {
        ++destructors;
        (void)host->log(context, PLUGIN_RUNTIME_LOG_INFO, bytes("DLL capture destroyed"));
    }
};
PluginRuntimeStatus PLUGIN_RUNTIME_CALL create(PluginRuntimeHandle owner, PluginRuntimeBytesV1 plugin, PluginRuntimeBytesV1 config,
                                PluginRuntimeHandle* output) noexcept
{
    if (!output)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    *output = 0;
    if (alive || !owner || !equals(plugin, "org.pluginruntime.plugin") ||
        (!equals(config, "\"stop\"") && !equals(config, "\"capture\"") && !equals(config, "\"capture-fail\"")))
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    context = owner;
    asynchronousStop = equals(config, "\"stop\"");
    failCleanup = equals(config, "\"capture-fail\"");
    alive = true;
    *output = 1;
    return PLUGIN_RUNTIME_OK;
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL start(PluginRuntimeHandle id, PluginRuntimeRequestId request) noexcept
{
    if (!alive || id != 1 || !request || started)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    started = true;
    if (asynchronousStop)
        return PLUGIN_RUNTIME_OK;
    if (!host->effect_create || !host->effect_ready)
        return PLUGIN_RUNTIME_E_UNSUPPORTED;
    auto status = host->effect_create(context, bytes("DLL capture"), 1, &effect);
    return status == PLUGIN_RUNTIME_OK ? host->effect_ready(context, effect, PLUGIN_RUNTIME_OK, {}) : status;
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL stop(PluginRuntimeHandle id, PluginRuntimeRequestId request) noexcept
{
    if (!alive || id != 1 || !request || outgoing || pendingStop)
        return PLUGIN_RUNTIME_E_BUSY;
    ++stops;
    if (asynchronousStop) {
        pendingStop = request;
        return PLUGIN_RUNTIME_PENDING;
    }
    started = false;
    return PLUGIN_RUNTIME_OK;
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL cancel(PluginRuntimeHandle id, PluginRuntimeRequestId request) noexcept
{
    if (!alive || id != 1 || request != pendingStop || !request)
        return PLUGIN_RUNTIME_E_NOT_FOUND;
    ++cancels;
    cancelled = true;
    return PLUGIN_RUNTIME_OK; // Cancellation does not waive the later completion.
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL destroy(PluginRuntimeHandle id) noexcept
{
    if (!alive || id != 1 || started || pendingStop || outgoing || effect || callback)
        return PLUGIN_RUNTIME_E_BUSY;
    ++destroys;
    alive = false;
    return PLUGIN_RUNTIME_OK;
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL ack(PluginRuntimeHandle id, PluginRuntimeRequestId request, PluginRuntimeStatus status, PluginRuntimeBytesV1) noexcept
{
    if (!alive || id != 1 || request != outgoing || !request)
        return PLUGIN_RUNTIME_E_NOT_FOUND;
    outgoing = 0;
    ++acks;
    ackStatus = status;
    return PLUGIN_RUNTIME_OK; // The lambda and its captured object remain owned until cleanup.
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL dispatch(PluginRuntimeHandle id, PluginRuntimeHandle token, PluginRuntimeBytesV1, PluginRuntimeRequestId request) noexcept
{
    if (!alive || !started || id != 1 || token != 7 || !request || !callback)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    callback();
    return PLUGIN_RUNTIME_OK;
}
PluginRuntimeStatus PLUGIN_RUNTIME_CALL cleanup(PluginRuntimeHandle id, PluginRuntimeHandle ownedEffect, PluginRuntimeHandle token,
                                 PluginRuntimeRequestId request) noexcept
{
    if (!alive || id != 1 || ownedEffect != effect || !effect || token != 1 || !request || outgoing)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    ++cleanups;
    if (failCleanup)
        return PLUGIN_RUNTIME_E_FAILED;
    callback = {}; // std::function, lambda and final Capture destructor all execute inside this DLL.
    effect = 0;
    return PLUGIN_RUNTIME_OK;
}
} // namespace
extern "C" PLUGIN_RUNTIME_EXPORT unsigned PLUGIN_RUNTIME_CALL plugin_runtime_business_fixture_queries() noexcept
{
    return queries;
}
extern "C" PLUGIN_RUNTIME_EXPORT unsigned PLUGIN_RUNTIME_CALL plugin_runtime_business_fixture_finish_all() noexcept
{
    if (!pendingStop)
        return 0;
    const auto request = pendingStop;
    pendingStop = 0;
    started = false;
    char json[] = "{\"cancelled\":false}";
    if (cancelled)
        std::memcpy(json, "{\"cancelled\":true}", sizeof("{\"cancelled\":true}"));
    const auto status =
        host->complete(context, request, PLUGIN_RUNTIME_OK, {reinterpret_cast<const uint8_t*>(json), std::strlen(json)});
    std::memset(json, 'x', sizeof(json)); // The production channel must already own its result copy.
    return status == PLUGIN_RUNTIME_OK ? 1u : 0u;
}
extern "C" PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_lifecycle_queue() noexcept
{
    try {
        if (!alive || !started || !effect || callback || outgoing)
            return PLUGIN_RUNTIME_E_CLOSED;
        callback = [capture = std::make_shared<Capture>(context)] {
            ++bodies;
            (void)host->log(capture->context, PLUGIN_RUNTIME_LOG_INFO, bytes("DLL callback ran"));
        };
        const auto status = host->dispatch(context, 7, bytes("{\"payload\":1}"), &outgoing);
        if (status != PLUGIN_RUNTIME_PENDING)
            callback = {};
        return status;
    } catch (...) {
        return PLUGIN_RUNTIME_E_FAILED;
    }
}
extern "C" PLUGIN_RUNTIME_EXPORT std::uint64_t PLUGIN_RUNTIME_CALL plugin_runtime_lifecycle_stat(unsigned field) noexcept
{
    const std::array<std::uint64_t, 10> values{
        bodies,   destructors, acks,          static_cast<std::uint64_t>(ackStatus), stops, pendingStop != 0, cancels,
        destroys, cleanups,    bool(callback)};
    return field < values.size() ? values[field] : 0;
}
extern "C" PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_query_v1(std::uint32_t abi, const PluginRuntimeHostV1* input,
                                                                  PluginRuntimePluginApiV1* output)
{
    ++queries;
    if (!input || !output || abi != PLUGIN_RUNTIME_ABI_MAJOR || input->header.struct_size < sizeof(*input) ||
        input->header.abi_major != PLUGIN_RUNTIME_ABI_MAJOR || input->reserved || input->header.reserved || !input->complete ||
        !input->log || !input->request_cancel)
        return PLUGIN_RUNTIME_E_UNSUPPORTED;
    if (output->header.struct_size < sizeof(*output))
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    PluginRuntimePluginApiV1 api{};
    static const PluginRuntimeBytesV1 plugins[] = {bytes("org.pluginruntime.plugin")};
    api.header = {sizeof(api), PLUGIN_RUNTIME_ABI_MAJOR, PLUGIN_RUNTIME_ABI_MINOR, 0};
    api.capabilities = input->capabilities & (PLUGIN_RUNTIME_CAP_DISPATCH | PLUGIN_RUNTIME_CAP_EFFECTS);
    api.required_host_capabilities = api.capabilities;
    api.module_id = bytes("org.pluginruntime.lifecycle");
    api.module_version = bytes("1.0.0");
    api.plugin_count = 1;
    api.plugins = plugins;
    api.create = create;
    api.start = start;
    api.request_stop = stop;
    api.destroy = destroy;
    api.cancel_request = cancel;
    api.request_complete = ack;
    if (api.capabilities & PLUGIN_RUNTIME_CAP_DISPATCH)
        api.dispatch = dispatch;
    if (api.capabilities & PLUGIN_RUNTIME_CAP_EFFECTS)
        api.request_cleanup = cleanup;
    std::memcpy(output, &api, sizeof(api));
    host = input;
    return PLUGIN_RUNTIME_OK;
}
