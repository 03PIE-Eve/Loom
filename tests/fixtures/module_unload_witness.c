/* Test-only unload witness. No business table or instance registry. */
#include <Windows.h>
#include <plugin_runtime_abi/plugin.h>

static volatile LONG* dynamic_detaches;
PLUGIN_RUNTIME_EXPORT PluginRuntimeStatus PLUGIN_RUNTIME_CALL plugin_runtime_fixture_unload_watch(volatile LONG* slot)
{
    if (!slot)
        return PLUGIN_RUNTIME_E_INVALID_ARGUMENT;
    dynamic_detaches = slot;
    return PLUGIN_RUNTIME_OK;
}
PLUGIN_RUNTIME_EXPORT void PLUGIN_RUNTIME_CALL plugin_runtime_fixture_unload_call(void(PLUGIN_RUNTIME_CALL* action)(void))
{
    if (action)
        action();
}
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)instance;
    if (reason == DLL_PROCESS_DETACH && !reserved && dynamic_detaches)
        InterlockedIncrement(dynamic_detaches);
    return TRUE;
}
