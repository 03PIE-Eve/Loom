/* Real C plugin using the production dispatch/effect table. Test exports only
 * ask the plugin to use its borrowed HostTable; no private host entry is called. */
#include <plugin_runtime_abi/plugin.h>
#include <string.h>

typedef struct ResourceInstance {
    PluginRuntimeHandle context, id;
    PluginRuntimeRequestId pending, latest, target_request;
    PluginRuntimeStatus last_status;
    unsigned acks, calls, cleanups;
    PluginRuntimeHandle order[256];
    int started, cancelled;
    PluginRuntimeStatus ack_return;
    char data[1024];
    uint64_t size;
    unsigned stops;
#ifdef FIXTURE_SERVICES
    PluginRuntimeRequestId held[300];
    unsigned char held_cancelled[300];
    unsigned held_count;
    PluginRuntimeRequestId cleanup_waiting, cleanup_operation;
    PluginRuntimeStatus cleanup_result;
    int cleanup_ready, start_pending, start_fail;
#endif
} ResourceInstance;
static const PluginRuntimeHostV1* host;
static ResourceInstance instances[4];
static PluginRuntimeHandle next_id = 1;
static unsigned queries;
static const uint8_t plugin_id[] = "org.pluginruntime.plugin";
static const PluginRuntimeBytesV1 plugins[] = {{plugin_id, sizeof(plugin_id) - 1}};
static ResourceInstance* find(PluginRuntimeHandle id)
{
    unsigned i;
    for (i = 0; i < 4; ++i)
        if (instances[i].id == id && id)
            return &instances[i];
    return 0;
}
static ResourceInstance* slot(unsigned index)
{
    return index < 4 && instances[index].id ? &instances[index] : 0;
}
static PluginRuntimeStatus PLUGIN_RUNTIME_CALL create(PluginRuntimeHandle context, PluginRuntimeBytesV1 plugin, PluginRuntimeBytesV1 config,
                                       PluginRuntimeHandle* output)
{
    unsigned i;
#ifndef FIXTURE_SERVICES
    (void)config;
#endif
    if (!output)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    *output = 0;
    if (!context || plugin.size != sizeof(plugin_id) - 1 || !plugin.data ||
        memcmp(plugin.data, plugin_id, sizeof(plugin_id) - 1))
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    for (i = 0; i < 4; ++i)
        if (!instances[i].id) {
            memset(&instances[i], 0, sizeof(instances[i]));
            instances[i].context = context;
            instances[i].id = next_id++;
#ifdef FIXTURE_SERVICES
            instances[i].start_pending =
                config.size == 15 && config.data && memcmp(config.data, "\"start-pending\"", 15) == 0;
            instances[i].start_fail =
                config.size == 12 && config.data && memcmp(config.data, "\"start-fail\"", 12) == 0;
#endif
            *output = instances[i].id;
            return PLUGIN_RUNTIME_OK;
        }
    return PLUGIN_RUNTIME_E_LIMIT;
}
static PluginRuntimeStatus PLUGIN_RUNTIME_CALL start(PluginRuntimeHandle id, PluginRuntimeRequestId request)
{
    ResourceInstance* value = find(id);
    if (!value || !request)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    value->started = 1;
#ifdef FIXTURE_SERVICES
    if (value->start_fail)
        return PLUGIN_RUNTIME_E_FAILED;
    if (value->start_pending) {
        value->pending = request;
        return PLUGIN_RUNTIME_PENDING;
    }
#endif
    return PLUGIN_RUNTIME_OK;
}
static PluginRuntimeStatus PLUGIN_RUNTIME_CALL stop(PluginRuntimeHandle id, PluginRuntimeRequestId request)
{
    ResourceInstance* value = find(id);
    if (!value || !request)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    if (value->pending
#ifdef FIXTURE_SERVICES
        || value->held_count
#endif
    )
        return PLUGIN_RUNTIME_E_BUSY;
    ++value->stops;
    value->started = 0;
    return PLUGIN_RUNTIME_OK;
}
static PluginRuntimeStatus PLUGIN_RUNTIME_CALL destroy(PluginRuntimeHandle id)
{
    ResourceInstance* value = find(id);
    if (!value)
        return PLUGIN_RUNTIME_E_NOT_FOUND;
    if (value->pending || value->started
#ifdef FIXTURE_SERVICES
        || value->held_count
#endif
    )
        return PLUGIN_RUNTIME_E_BUSY;
    /* Keep host-side test diagnostics, but never expose the instance as alive. */
    value->id = 0;
    return PLUGIN_RUNTIME_OK;
}
static PluginRuntimeStatus PLUGIN_RUNTIME_CALL cancel(PluginRuntimeHandle id, PluginRuntimeRequestId request)
{
    ResourceInstance* value = find(id);
#ifdef FIXTURE_SERVICES
    unsigned i;
    if (value)
        for (i = 0; i < value->held_count; ++i)
            if (value->held[i] == request) {
                value->held_cancelled[i] = 1;
                return PLUGIN_RUNTIME_OK;
            }
#endif
    if (!value || value->pending != request)
        return PLUGIN_RUNTIME_E_NOT_FOUND;
#ifdef FIXTURE_SERVICES
    if (value->ack_return == PLUGIN_RUNTIME_PENDING)
        return PLUGIN_RUNTIME_PENDING;
#endif
    value->cancelled = 1;
    return PLUGIN_RUNTIME_OK;
}
static PluginRuntimeStatus PLUGIN_RUNTIME_CALL ack(PluginRuntimeHandle id, PluginRuntimeRequestId request, PluginRuntimeStatus status, PluginRuntimeBytesV1 data)
{
    ResourceInstance* value = find(id);
    if (!value || !request || (data.size && !data.data) || data.size > sizeof(value->data))
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    ++value->acks;
    value->latest = request;
    value->last_status = status;
    value->size = data.size;
    if (data.size)
        memcpy(value->data, data.data, (size_t)data.size);
#ifdef FIXTURE_SERVICES
    if (request == value->cleanup_operation) {
        value->cleanup_result = status;
        value->cleanup_ready = 1;
    }
#endif
    return value->ack_return;
}
static PluginRuntimeStatus PLUGIN_RUNTIME_CALL dispatch(PluginRuntimeHandle id, PluginRuntimeHandle callback, PluginRuntimeBytesV1 data,
                                         PluginRuntimeRequestId request)
{
    ResourceInstance* value = find(id);
    if (!value || !value->started || !request || (data.size && !data.data) || data.size > sizeof(value->data))
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    if (value->pending)
        return PLUGIN_RUNTIME_E_BUSY;
    ++value->calls;
    value->target_request = request;
    value->size = data.size;
    if (data.size)
        memcpy(value->data, data.data, (size_t)data.size);
    if (callback == 8)
        return PLUGIN_RUNTIME_OK;
    if (callback == 9) {
        if (host->complete(value->context, request, PLUGIN_RUNTIME_OK, data) != PLUGIN_RUNTIME_OK)
            return PLUGIN_RUNTIME_E_FAILED;
        return PLUGIN_RUNTIME_PENDING;
    }
    if (callback != 7)
        return PLUGIN_RUNTIME_E_NOT_FOUND;
    value->pending = request;
    value->cancelled = 0;
    return PLUGIN_RUNTIME_PENDING;
}
static PluginRuntimeStatus PLUGIN_RUNTIME_CALL cleanup(PluginRuntimeHandle id, PluginRuntimeHandle effect, PluginRuntimeHandle callback,
                                        PluginRuntimeRequestId request)
{
    ResourceInstance* value = find(id);
    if (!value || !effect || !request)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    if (value->pending || value->cleanups >= 256)
        return PLUGIN_RUNTIME_E_BUSY;
    value->order[value->cleanups++] = callback;
#ifdef FIXTURE_SERVICES
    if (callback == 15) {
        const PluginRuntimeServiceKeyV1 key = {{(const uint8_t*)"test.service", 12}, 1, 0, 1};
        const PluginRuntimeBytesV1 caps = {(const uint8_t*)"[]", 2}, method = {(const uint8_t*)"cleanup", 7},
                            payload = {(const uint8_t*)"{}", 2};
        value->cleanup_waiting = request;
        if (host->service_invoke(value->context, &key, 0, caps, method, payload, &value->cleanup_operation) !=
            PLUGIN_RUNTIME_PENDING)
            return PLUGIN_RUNTIME_E_FAILED;
        return PLUGIN_RUNTIME_PENDING;
    }
    if (callback == 16) {
        const PluginRuntimeServiceKeyV1 key = {{(const uint8_t*)"test.unbound", 12}, 1, 0, 1};
        const PluginRuntimeBytesV1 caps = {(const uint8_t*)"[]", 2}, method = {(const uint8_t*)"cleanup", 7},
                            payload = {(const uint8_t*)"{}", 2};
        PluginRuntimeRequestId output = 77;
        return host->service_invoke(value->context, &key, 0, caps, method, payload, &output) == PLUGIN_RUNTIME_E_CLOSED &&
                       !output
                   ? PLUGIN_RUNTIME_OK
                   : PLUGIN_RUNTIME_E_FAILED;
    }
#endif
    if (callback == 13)
        return PLUGIN_RUNTIME_E_FAILED;
    if (callback == 12) {
        value->pending = request;
        value->size = 0;
        value->cancelled = 0;
        return PLUGIN_RUNTIME_PENDING;
    }
    return PLUGIN_RUNTIME_OK;
}
PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_resource_dispatch(unsigned index, PluginRuntimeHandle callback,
                                                                PluginRuntimeBytesV1 data, PluginRuntimeRequestId* output)
{
    ResourceInstance* value = slot(index);
    return value ? host->dispatch(value->context, callback, data, output) : PLUGIN_RUNTIME_E_NOT_FOUND;
}
PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_resource_cancel(unsigned index, PluginRuntimeRequestId request)
{
    ResourceInstance* value = slot(index);
    return value ? host->request_cancel(value->context, request) : PLUGIN_RUNTIME_E_NOT_FOUND;
}
PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_resource_effect(unsigned index, PluginRuntimeHandle callback,
                                                              PluginRuntimeHandle* output)
{
    static const PluginRuntimeBytesV1 label = {(const uint8_t*)"native.resource", 15};
    ResourceInstance* value = slot(index);
    return value ? host->effect_create(value->context, label, callback, output) : PLUGIN_RUNTIME_E_NOT_FOUND;
}
PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_resource_ready(unsigned index, PluginRuntimeHandle effect, PluginRuntimeStatus status)
{
    static const PluginRuntimeBytesV1 none = {0, 0};
    ResourceInstance* value = slot(index);
    return value ? host->effect_ready(value->context, effect, status, none) : PLUGIN_RUNTIME_E_NOT_FOUND;
}
PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_resource_close(unsigned index, PluginRuntimeHandle effect,
                                                             PluginRuntimeRequestId* output)
{
    ResourceInstance* value = slot(index);
    return value ? host->effect_request_cleanup(value->context, effect, output) : PLUGIN_RUNTIME_E_NOT_FOUND;
}
PLUGIN_RUNTIME_EXPORT unsigned PLUGIN_RUNTIME_CALL plugin_runtime_business_fixture_finish_all(void)
{
    unsigned i, count = 0;
    for (i = 0; i < 4; ++i) {
        ResourceInstance* value = slot(i);
#ifdef FIXTURE_SERVICES
        if (value && value->held_count) {
            unsigned j;
            const PluginRuntimeBytesV1 empty = {0, 0};
            for (j = 0; j < value->held_count; ++j)
                if (value->held[j] &&
                    host->complete(value->context, value->held[j],
                                   value->held_cancelled[j] ? PLUGIN_RUNTIME_E_CANCELLED : PLUGIN_RUNTIME_OK, empty) == PLUGIN_RUNTIME_OK) {
                    value->held[j] = 0;
                    ++count;
                }
            while (value->held_count && !value->held[value->held_count - 1])
                --value->held_count;
        }
        if (value && value->cleanup_waiting && value->cleanup_ready) {
            const PluginRuntimeBytesV1 empty = {0, 0};
            if (host->complete(value->context, value->cleanup_waiting, value->cleanup_result, empty) == PLUGIN_RUNTIME_OK) {
                value->cleanup_waiting = 0;
                value->cleanup_ready = 0;
                ++count;
            }
        }
#endif
        if (value && value->pending) {
            PluginRuntimeRequestId pending = value->pending;
            PluginRuntimeBytesV1 data = {(const uint8_t*)value->data, value->size};
            PluginRuntimeStatus status = value->cancelled ? PLUGIN_RUNTIME_E_CANCELLED : PLUGIN_RUNTIME_OK;
            value->pending = 0;
            if (host->complete(value->context, pending, status, data) != PLUGIN_RUNTIME_OK)
                value->pending = pending;
            else
                ++count;
        }
    }
    return count;
}
PLUGIN_RUNTIME_EXPORT unsigned PLUGIN_RUNTIME_CALL plugin_runtime_business_fixture_queries(void)
{
    return queries;
}
PLUGIN_RUNTIME_EXPORT uint64_t PLUGIN_RUNTIME_CALL plugin_runtime_resource_stat(unsigned index, unsigned field)
{
    ResourceInstance* value = index < 4 ? &instances[index] : 0;
    if (!value)
        return 0;
    switch (field) {
    case 0:
        return value->acks;
    case 1:
        return value->calls;
    case 2:
        return value->cleanups;
    case 3:
        return (uint64_t)(int64_t)value->last_status;
    case 4:
        return value->pending;
    case 5:
        return value->latest;
    case 7:
        return value->stops;
    case 6:
        return value->target_request;
    default:
        return field >= 10 && field < 266 ? value->order[field - 10] : 0;
    }
}
PLUGIN_RUNTIME_EXPORT void PLUGIN_RUNTIME_CALL plugin_runtime_resource_ack_status(unsigned index, PluginRuntimeStatus status)
{
    ResourceInstance* value = slot(index);
    if (value)
        value->ack_return = status;
}
PLUGIN_RUNTIME_EXPORT PluginRuntimeBytesV1 PLUGIN_RUNTIME_CALL plugin_runtime_resource_result(unsigned index)
{
    PluginRuntimeBytesV1 value = {0, 0};
    if (index < 4) {
        value.data = (const uint8_t*)instances[index].data;
        value.size = instances[index].size;
    }
    return value;
}
#ifdef FIXTURE_SERVICES
static PluginRuntimeStatus PLUGIN_RUNTIME_CALL invoke_service(PluginRuntimeHandle id, PluginRuntimeHandle token, PluginRuntimeBytesV1 method,
                                               PluginRuntimeBytesV1 payload, PluginRuntimeRequestId request)
{
    ResourceInstance* value = find(id);
    if (!method.size || !method.data)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    if (token == 10) {
        if (!value || !value->started || !request)
            return PLUGIN_RUNTIME_E_CLOSED;
        if (value->held_count >= 300)
            return PLUGIN_RUNTIME_E_LIMIT;
        value->held_cancelled[value->held_count] = 0;
        value->held[value->held_count++] = request;
        ++value->calls;
        return PLUGIN_RUNTIME_PENDING;
    }
    return dispatch(id, token, payload, request);
}
PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_service_register(unsigned index, PluginRuntimeHandle effect,
                                                               const PluginRuntimeServiceKeyV1* key,
                                                               const PluginRuntimeServiceMetadataV1* metadata,
                                                               PluginRuntimeHandle token, PluginRuntimeHandle* output)
{
    ResourceInstance* value = slot(index);
    return value ? host->service_register(value->context, effect, key, metadata, token, output) : PLUGIN_RUNTIME_E_NOT_FOUND;
}
PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_service_withdraw(unsigned index, PluginRuntimeHandle binding,
                                                               PluginRuntimeRequestId* output)
{
    ResourceInstance* value = slot(index);
    return value ? host->service_withdraw(value->context, binding, output) : PLUGIN_RUNTIME_E_NOT_FOUND;
}
PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_service_invoke(unsigned index, const PluginRuntimeServiceKeyV1* key,
                                                             uint32_t minor, PluginRuntimeBytesV1 caps, PluginRuntimeBytesV1 method,
                                                             PluginRuntimeBytesV1 payload, PluginRuntimeRequestId* output)
{
    ResourceInstance* value = slot(index);
    return value ? host->service_invoke(value->context, key, minor, caps, method, payload, output) : PLUGIN_RUNTIME_E_NOT_FOUND;
}
#endif
PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_query_v1(uint32_t major, const PluginRuntimeHostV1* table,
                                                       PluginRuntimePluginApiV1* output)
{
    PluginRuntimePluginApiV1 api;
    uint32_t capacity;
    ++queries;
    if (major != PLUGIN_RUNTIME_ABI_MAJOR || !table || !output ||
        (table->capabilities & (PLUGIN_RUNTIME_CAP_DISPATCH | PLUGIN_RUNTIME_CAP_EFFECTS)) !=
            (PLUGIN_RUNTIME_CAP_DISPATCH | PLUGIN_RUNTIME_CAP_EFFECTS))
        return PLUGIN_RUNTIME_E_UNSUPPORTED;
    capacity = output->header.struct_size;
    memset(&api, 0, sizeof(api));
    api.header.struct_size = sizeof(api);
    api.header.abi_major = PLUGIN_RUNTIME_ABI_MAJOR;
    api.capabilities = PLUGIN_RUNTIME_CAP_DISPATCH | PLUGIN_RUNTIME_CAP_EFFECTS;
    api.required_host_capabilities = api.capabilities;
#ifdef FIXTURE_SERVICES
    api.capabilities = PLUGIN_RUNTIME_CAP_ALL;
    api.required_host_capabilities = PLUGIN_RUNTIME_CAP_ALL;
    api.invoke_service = invoke_service;
#endif
    api.module_id.data = (const uint8_t*)FIXTURE_ID;
    api.module_id.size = sizeof(FIXTURE_ID) - 1;
    api.module_version.data = (const uint8_t*)"1.0.0";
    api.module_version.size = 5;
    api.plugins = plugins;
    api.plugin_count = 1;
    api.create = create;
    api.start = start;
    api.request_stop = stop;
    api.destroy = destroy;
    api.cancel_request = cancel;
    api.request_complete = ack;
    api.dispatch = dispatch;
    api.request_cleanup = cleanup;
    memcpy(output, &api, capacity < sizeof(api) ? capacity : sizeof(api));
    if (capacity < sizeof(api))
        return PLUGIN_RUNTIME_E_UNSUPPORTED;
    host = table;
    return PLUGIN_RUNTIME_OK;
}
