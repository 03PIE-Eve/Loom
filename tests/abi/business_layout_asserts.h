/* Shared C11/C++17 assertions exercise exactly the same ABI layout. */
#include <plugin_runtime_abi/plugin.h>
#include <stddef.h>
#ifdef __cplusplus
#define ABI_ASSERT static_assert
#define ABI_ALIGN alignof
#else
#define ABI_ASSERT _Static_assert
#define ABI_ALIGN _Alignof
#endif
ABI_ASSERT(sizeof(PluginRuntimeStatus) == 4, "status width");
ABI_ASSERT(sizeof(PluginRuntimeHandle) == 8 && sizeof(PluginRuntimeRequestId) == 8, "handle width");
ABI_ASSERT(PLUGIN_RUNTIME_OK == 0 && PLUGIN_RUNTIME_PENDING == 1 && PLUGIN_RUNTIME_E_ABI_PROTOCOL == -7, "wire codes");
ABI_ASSERT(sizeof(PluginRuntimeTableHeaderV1) == 16, "table header");
ABI_ASSERT(offsetof(PluginRuntimeTableHeaderV1, struct_size) == 0, "header size");
ABI_ASSERT(offsetof(PluginRuntimeTableHeaderV1, abi_major) == 4, "header major");
ABI_ASSERT(offsetof(PluginRuntimeTableHeaderV1, abi_minor) == 8, "header minor");
ABI_ASSERT(offsetof(PluginRuntimeTableHeaderV1, reserved) == 12, "header reserved");
#if UINTPTR_MAX == UINT64_MAX
ABI_ASSERT(sizeof(PluginRuntimeBytesV1) == 16 && ABI_ALIGN(PluginRuntimeBytesV1) == 8, "bytes");
ABI_ASSERT(offsetof(PluginRuntimeBytesV1, data) == 0 && offsetof(PluginRuntimeBytesV1, size) == 8, "byte span offsets");
ABI_ASSERT(sizeof(PluginRuntimeServiceKeyV1) == 32, "service key");
ABI_ASSERT(offsetof(PluginRuntimeServiceKeyV1, name) == 0, "service name");
ABI_ASSERT(offsetof(PluginRuntimeServiceKeyV1, interface_major) == 16, "service major");
ABI_ASSERT(offsetof(PluginRuntimeServiceKeyV1, reserved) == 20, "service reserved");
ABI_ASSERT(offsetof(PluginRuntimeServiceKeyV1, realm) == 24, "realm offset");
ABI_ASSERT(sizeof(PluginRuntimeServiceMetadataV1) == 24, "metadata");
ABI_ASSERT(offsetof(PluginRuntimeServiceMetadataV1, struct_size) == 0, "metadata size");
ABI_ASSERT(offsetof(PluginRuntimeServiceMetadataV1, minor) == 4, "metadata minor");
ABI_ASSERT(offsetof(PluginRuntimeServiceMetadataV1, capabilities_json) == 8, "capabilities offset");
ABI_ASSERT(sizeof(PluginRuntimeHostV1) == 112 && ABI_ALIGN(PluginRuntimeHostV1) == 8, "host");
ABI_ASSERT(offsetof(PluginRuntimeHostV1, capabilities) == 16, "host capabilities");
ABI_ASSERT(offsetof(PluginRuntimeHostV1, reserved) == 24, "host reserved");
ABI_ASSERT(offsetof(PluginRuntimeHostV1, complete) == 32, "complete");
ABI_ASSERT(offsetof(PluginRuntimeHostV1, log) == 40, "log");
ABI_ASSERT(offsetof(PluginRuntimeHostV1, request_cancel) == 48, "request cancel");
ABI_ASSERT(offsetof(PluginRuntimeHostV1, dispatch) == 56, "dispatch");
ABI_ASSERT(offsetof(PluginRuntimeHostV1, service_register) == 64, "service register");
ABI_ASSERT(offsetof(PluginRuntimeHostV1, service_withdraw) == 72, "service withdraw");
ABI_ASSERT(offsetof(PluginRuntimeHostV1, service_invoke) == 80, "service invoke");
ABI_ASSERT(offsetof(PluginRuntimeHostV1, effect_create) == 88, "effect create");
ABI_ASSERT(offsetof(PluginRuntimeHostV1, effect_ready) == 96, "effect ready");
ABI_ASSERT(offsetof(PluginRuntimeHostV1, effect_request_cleanup) == 104, "effect cleanup");
ABI_ASSERT(sizeof(PluginRuntimePluginApiV1) == 152 && ABI_ALIGN(PluginRuntimePluginApiV1) == 8, "plugin");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, capabilities) == 16, "plugin capabilities");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, required_host_capabilities) == 24, "plugin required capabilities");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, module_id) == 32, "module id");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, module_version) == 48, "module version");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, plugin_count) == 64, "plugin count");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, reserved) == 68, "plugin reserved");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, plugins) == 72, "catalog");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, create) == 80, "create");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, start) == 88, "start");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, request_stop) == 96, "stop");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, destroy) == 104, "destroy");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, cancel_request) == 112, "cancel");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, request_complete) == 120, "request complete");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, dispatch) == 128, "plugin dispatch");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, invoke_service) == 136, "plugin service");
ABI_ASSERT(offsetof(PluginRuntimePluginApiV1, request_cleanup) == 144, "plugin cleanup");
ABI_ASSERT(sizeof(PluginRuntimeQueryFnV1) == 8, "query entry");
#endif
#undef ABI_ASSERT
#undef ABI_ALIGN
