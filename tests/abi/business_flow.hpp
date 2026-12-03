/** @file business_flow.hpp
 * @brief 测试宿主仅记录已发请求及复制值，不实现 Kernel/服务/effect 桥。
 */
#pragma once
#include <plugin_runtime_abi/plugin.h>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace business_test {
inline void check(bool value, const char* expression)
{
    if (!value)
        throw std::runtime_error(expression);
}
#define BIZ_CHECK(x) ::business_test::check((x), #x)
inline PluginRuntimeBytesV1 bytes(const std::string& text)
{
    return {reinterpret_cast<const uint8_t*>(text.data()), text.size()};
}
struct Completion {
    PluginRuntimeRequestId id;
    PluginRuntimeStatus status;
    std::string data;
    std::thread::id thread;
};
struct Trace {
    std::mutex mutex;
    std::map<PluginRuntimeRequestId, PluginRuntimeHandle> pending;
    std::vector<Completion> completions;
    std::vector<std::string> logs;
};
inline Trace trace;
inline PluginRuntimeStatus PLUGIN_RUNTIME_CALL complete(PluginRuntimeHandle context, PluginRuntimeRequestId request, PluginRuntimeStatus status,
                                         PluginRuntimeBytesV1 result) noexcept
{
    std::lock_guard<std::mutex> lock(trace.mutex);
    auto found = trace.pending.find(request);
    if (found == trace.pending.end() || found->second != context || status > PLUGIN_RUNTIME_OK || status < PLUGIN_RUNTIME_E_BUSY)
        return PLUGIN_RUNTIME_E_ABI_PROTOCOL;
    if ((result.size && !result.data) || result.size > PLUGIN_RUNTIME_MAX_JSON_BYTES)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    std::string data;
    if (result.size)
        data.assign(reinterpret_cast<const char*>(result.data), static_cast<std::size_t>(result.size));
    trace.completions.push_back({request, status, std::move(data), std::this_thread::get_id()});
    trace.pending.erase(found);
    return PLUGIN_RUNTIME_OK;
}
inline PluginRuntimeStatus PLUGIN_RUNTIME_CALL log(PluginRuntimeHandle context, uint32_t level, PluginRuntimeBytesV1 text) noexcept
{
    if (context != 42 || level > PLUGIN_RUNTIME_LOG_ERROR || !text.data || text.size > PLUGIN_RUNTIME_MAX_LOG_BYTES)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    std::lock_guard<std::mutex> lock(trace.mutex);
    trace.logs.emplace_back(reinterpret_cast<const char*>(text.data), static_cast<std::size_t>(text.size));
    return PLUGIN_RUNTIME_OK;
}
inline PluginRuntimeStatus PLUGIN_RUNTIME_CALL cancel(PluginRuntimeHandle, PluginRuntimeRequestId) noexcept
{
    return PLUGIN_RUNTIME_E_NOT_FOUND;
}
/* Negotiation-only sentinels: these slots are never used as a production host. */
template <class... Args> PluginRuntimeStatus PLUGIN_RUNTIME_CALL unavailable(Args...) noexcept
{
    return PLUGIN_RUNTIME_E_UNSUPPORTED;
}
inline PluginRuntimeHostV1 makeHost(uint64_t capabilities = 0)
{
    PluginRuntimeHostV1 host{};
    host.header = {sizeof(host), PLUGIN_RUNTIME_ABI_MAJOR, PLUGIN_RUNTIME_ABI_MINOR, 0};
    host.capabilities = capabilities;
    host.complete = complete;
    host.log = log;
    host.request_cancel = cancel;
    if (capabilities & PLUGIN_RUNTIME_CAP_DISPATCH)
        host.dispatch = unavailable<PluginRuntimeHandle, PluginRuntimeHandle, PluginRuntimeBytesV1, PluginRuntimeRequestId*>;
    if (capabilities & PLUGIN_RUNTIME_CAP_SERVICES) {
        host.service_register = unavailable<PluginRuntimeHandle, PluginRuntimeHandle, const PluginRuntimeServiceKeyV1*,
                                            const PluginRuntimeServiceMetadataV1*, PluginRuntimeHandle, PluginRuntimeHandle*>;
        host.service_withdraw = unavailable<PluginRuntimeHandle, PluginRuntimeHandle, PluginRuntimeRequestId*>;
        host.service_invoke = unavailable<PluginRuntimeHandle, const PluginRuntimeServiceKeyV1*, uint32_t, PluginRuntimeBytesV1,
                                          PluginRuntimeBytesV1, PluginRuntimeBytesV1, PluginRuntimeRequestId*>;
    }
    if (capabilities & PLUGIN_RUNTIME_CAP_EFFECTS) {
        host.effect_create = unavailable<PluginRuntimeHandle, PluginRuntimeBytesV1, PluginRuntimeHandle, PluginRuntimeHandle*>;
        host.effect_ready = unavailable<PluginRuntimeHandle, PluginRuntimeHandle, PluginRuntimeStatus, PluginRuntimeBytesV1>;
        host.effect_request_cleanup = unavailable<PluginRuntimeHandle, PluginRuntimeHandle, PluginRuntimeRequestId*>;
    }
    return host;
}
/* Process-lifetime immutable tables, including in native resident-DLL tests. */
inline const PluginRuntimeHostV1 baseHost = makeHost();
inline const PluginRuntimeHostV1 fullHost = makeHost(PLUGIN_RUNTIME_CAP_ALL);
using Finish = PluginRuntimeStatus(PLUGIN_RUNTIME_CALL*)(PluginRuntimeHandle);
inline void issue(PluginRuntimeRequestId id)
{
    std::lock_guard<std::mutex> lock(trace.mutex);
    BIZ_CHECK(trace.pending.emplace(id, 42).second);
}
inline void exercise(const PluginRuntimePluginApiV1& api, Finish finish)
{
    std::string config = "{\"value\":1}";
    const auto original = config;
    PluginRuntimeHandle instance = 99;
    BIZ_CHECK(api.create(0, bytes("org.pluginruntime.plugin"), bytes(config), &instance) == PLUGIN_RUNTIME_E_INVALID_ARGUMENT);
    BIZ_CHECK(instance == 0);
    BIZ_CHECK(api.create(42, bytes("org.pluginruntime.plugin"), bytes(config), &instance) == PLUGIN_RUNTIME_OK && instance);
    config.assign(config.size(), 'x');
    issue(100);
    BIZ_CHECK(api.start(instance, 100) == PLUGIN_RUNTIME_PENDING);
    BIZ_CHECK(trace.logs.size() == 1 && trace.logs[0] == original);
    BIZ_CHECK(api.cancel_request(instance, 100) == PLUGIN_RUNTIME_OK);
    BIZ_CHECK(trace.pending.size() == 1 && trace.completions.empty());
    BIZ_CHECK(api.request_stop(instance, 101) == PLUGIN_RUNTIME_E_BUSY);
    BIZ_CHECK(api.destroy(instance) == PLUGIN_RUNTIME_E_BUSY);
    PluginRuntimeStatus finished = PLUGIN_RUNTIME_E_FAILED;
    std::thread worker([&] { finished = finish(instance); });
    worker.join();
    BIZ_CHECK(finished == PLUGIN_RUNTIME_OK && trace.pending.empty() && trace.completions.size() == 1);
    BIZ_CHECK(trace.completions[0].status == PLUGIN_RUNTIME_E_CANCELLED && trace.completions[0].data == original);
    BIZ_CHECK(trace.completions[0].thread != std::this_thread::get_id());
    BIZ_CHECK(finish(instance) == PLUGIN_RUNTIME_E_NOT_FOUND);
    BIZ_CHECK(baseHost.complete(42, 100, PLUGIN_RUNTIME_OK, {}) == PLUGIN_RUNTIME_E_ABI_PROTOCOL);
    if (api.capabilities & PLUGIN_RUNTIME_CAP_SERVICES) {
        std::string payload = "{\"echo\":2}";
        const auto sent = payload;
        issue(102);
        BIZ_CHECK(api.invoke_service(instance, 7, bytes("echo"), bytes(payload), 102) == PLUGIN_RUNTIME_PENDING);
        payload.assign(payload.size(), 'y');
        BIZ_CHECK(finish(instance) == PLUGIN_RUNTIME_OK && trace.completions.back().data == sent);
    }
    if (api.capabilities & PLUGIN_RUNTIME_CAP_DISPATCH) {
        issue(103);
        BIZ_CHECK(api.dispatch(instance, 7, bytes("[3]"), 103) == PLUGIN_RUNTIME_PENDING);
        BIZ_CHECK(finish(instance) == PLUGIN_RUNTIME_OK && trace.completions.back().data == "[3]");
    }
    if (api.capabilities & PLUGIN_RUNTIME_CAP_EFFECTS)
        BIZ_CHECK(api.request_cleanup(instance, 1, 7, 104) == PLUGIN_RUNTIME_E_NOT_FOUND);
    BIZ_CHECK(api.request_complete(instance, 999, PLUGIN_RUNTIME_OK, {}) == PLUGIN_RUNTIME_E_NOT_FOUND);
    BIZ_CHECK(api.request_stop(instance, 105) == PLUGIN_RUNTIME_OK);
    BIZ_CHECK(api.destroy(instance) == PLUGIN_RUNTIME_OK);
    BIZ_CHECK(api.destroy(instance) == PLUGIN_RUNTIME_E_NOT_FOUND);
    BIZ_CHECK(trace.pending.empty());
    BIZ_CHECK(trace.completions[0].data == original);
    PluginRuntimeHandle next = 0;
    BIZ_CHECK(api.create(42, bytes("org.pluginruntime.plugin"), bytes("{}"), &next) == PLUGIN_RUNTIME_OK && next != instance);
    BIZ_CHECK(api.destroy(next) == PLUGIN_RUNTIME_OK);
}
} // namespace business_test
