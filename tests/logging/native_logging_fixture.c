/** @brief Generic Native ABI fixture for log admission and finalization. */
#include <plugin_runtime_abi/module_query.h>
#include <plugin_runtime_abi/plugin.h>
#include <string.h>

#define SPAN(literal) {(const uint8_t*)(literal), sizeof(literal) - 1}
#define SLOT_COUNT 4
#define MODULE_ID "org.pluginruntime.test.native.logging"
#define MODULE_VERSION "1.0.0"
#define ALPHA "test.native.alpha"
#define BRAVO "test.native.bravo"

typedef struct LoggingInstance {
    PluginRuntimeHandle context;
    int started;
} LoggingInstance;

static const PluginRuntimeHostV1* log_host;
static LoggingInstance slots[SLOT_COUNT];
static PluginRuntimeHandle retired_context;
static const PluginRuntimeBytesV1 plugin_ids[] = {SPAN(ALPHA), SPAN(BRAVO)};
static const PluginRuntimeQueryBytesV1 descriptor_ids[] = {SPAN(ALPHA), SPAN(BRAVO)};

static LoggingInstance* find_instance(PluginRuntimeHandle id)
{
    if (!id || id > SLOT_COUNT || !slots[id - 1].context)
        return 0;
    return &slots[id - 1];
}

static PluginRuntimeStatus PLUGIN_RUNTIME_CALL create(PluginRuntimeHandle context, PluginRuntimeBytesV1 plugin, PluginRuntimeBytesV1 config,
                                       PluginRuntimeHandle* instance)
{
    unsigned slot;
    (void)plugin;
    (void)config;
    if (!context || !instance)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    *instance = 0;
    for (slot = 0; slot < SLOT_COUNT; ++slot) {
        if (!slots[slot].context) {
            slots[slot].context = context;
            *instance = slot + 1;
            return PLUGIN_RUNTIME_OK;
        }
    }
    return PLUGIN_RUNTIME_E_LIMIT;
}

static PluginRuntimeStatus PLUGIN_RUNTIME_CALL start(PluginRuntimeHandle id, PluginRuntimeRequestId request)
{
    LoggingInstance* value = find_instance(id);
    static const PluginRuntimeBytesV1 message = SPAN("native fixture started");
    if (!value || !request || value->started)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    value->started = 1;
    return log_host->log(value->context, PLUGIN_RUNTIME_LOG_INFO, message);
}

static PluginRuntimeStatus PLUGIN_RUNTIME_CALL stop(PluginRuntimeHandle id, PluginRuntimeRequestId request)
{
    LoggingInstance* value = find_instance(id);
    if (!value || !request)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    value->started = 0;
    return PLUGIN_RUNTIME_OK;
}

static PluginRuntimeStatus PLUGIN_RUNTIME_CALL destroy(PluginRuntimeHandle id)
{
    LoggingInstance* value = find_instance(id);
    static const PluginRuntimeBytesV1 message = SPAN("native fixture destroyed");
    PluginRuntimeStatus status;
    if (!value || value->started)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    status = log_host->log(value->context, PLUGIN_RUNTIME_LOG_WARNING, message);
    if (status != PLUGIN_RUNTIME_OK && status != PLUGIN_RUNTIME_E_LIMIT)
        return status;
    retired_context = value->context;
    memset(value, 0, sizeof(*value));
    return PLUGIN_RUNTIME_OK;
}

static PluginRuntimeStatus PLUGIN_RUNTIME_CALL cancel(PluginRuntimeHandle id, PluginRuntimeRequestId request)
{
    (void)id;
    (void)request;
    return PLUGIN_RUNTIME_E_NOT_FOUND;
}

static PluginRuntimeStatus PLUGIN_RUNTIME_CALL complete(PluginRuntimeHandle id, PluginRuntimeRequestId request, PluginRuntimeStatus status,
                                         PluginRuntimeBytesV1 result)
{
    (void)id;
    (void)request;
    (void)status;
    (void)result;
    return PLUGIN_RUNTIME_E_NOT_FOUND;
}

PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_logging_fixture_emit(PluginRuntimeHandle slot, uint32_t level, PluginRuntimeBytesV1 text)
{
    const LoggingInstance* value = find_instance(slot);
    return log_host->log(value ? value->context : retired_context, level, text);
}

PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_query_v1(uint32_t major, const PluginRuntimeHostV1* host, PluginRuntimePluginApiV1* output)
{
    const PluginRuntimePluginApiV1 table = {
        {sizeof(PluginRuntimePluginApiV1), PLUGIN_RUNTIME_ABI_MAJOR, PLUGIN_RUNTIME_ABI_MINOR, 0},
        0, 0, SPAN(MODULE_ID), SPAN(MODULE_VERSION), 2, 0, plugin_ids,
        create, start, stop, destroy, cancel, complete, 0, 0, 0
    };
    if (!host || !host->log || !output || major != PLUGIN_RUNTIME_ABI_MAJOR ||
        output->header.struct_size < sizeof(table))
        return PLUGIN_RUNTIME_E_UNSUPPORTED;
    *output = table;
    log_host = host;
    return PLUGIN_RUNTIME_OK;
}

PluginRuntimeQueryStatus PLUGIN_RUNTIME_QUERY_CALL plugin_runtime_module_query_v1(const PluginRuntimeModuleQueryV1* request,
                                                         PluginRuntimeModuleDescriptorV1* output)
{
    const PluginRuntimeModuleDescriptorV1 descriptor = {
        {sizeof(PluginRuntimeModuleDescriptorV1), PLUGIN_RUNTIME_MODULE_QUERY_MAJOR, PLUGIN_RUNTIME_MODULE_QUERY_MINOR, 0},
        PLUGIN_RUNTIME_ABI_MAJOR, PLUGIN_RUNTIME_ABI_MINOR, PLUGIN_RUNTIME_MODULE_RESIDENT,
        SPAN(MODULE_ID), SPAN(MODULE_VERSION), 2, 0, descriptor_ids
    };
    if (!request || !output || request->header.query_major != PLUGIN_RUNTIME_MODULE_QUERY_MAJOR ||
        request->header.query_minor != PLUGIN_RUNTIME_MODULE_QUERY_MINOR ||
        request->header.struct_size < sizeof(*request) || output->header.struct_size < sizeof(descriptor))
        return PLUGIN_RUNTIME_QUERY_UNSUPPORTED;
    *output = descriptor;
    return PLUGIN_RUNTIME_QUERY_OK;
}
