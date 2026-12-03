/* Independent C11 layout proof for the optional extension, not a C++ typedef. */
#include <plugin_runtime_abi/state.h>
#include <stddef.h>
_Static_assert(sizeof(void*) == 8, "state ABI matrix is x64");
_Static_assert(sizeof(PluginRuntimeStateSchemaV1) == 144, "schema layout");
_Static_assert(offsetof(PluginRuntimeStateSchemaV1, id) == 16, "schema bytes");
_Static_assert(sizeof(PluginRuntimeStateBufferV1) == 32, "buffer layout");
_Static_assert(offsetof(PluginRuntimeStateBufferV1, data) == 8, "buffer pointer");
_Static_assert(offsetof(PluginRuntimeStateBufferV1, size) == 24, "buffer length");
_Static_assert(sizeof(PluginRuntimeStateApiV1) == 48, "extension table layout");
_Static_assert(offsetof(PluginRuntimeStateApiV1, describe) == 16, "extension prefix");
int stateWireLayout(void)
{
    return 1;
}
