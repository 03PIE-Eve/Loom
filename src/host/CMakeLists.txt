add_subdirectory(lifecycle)
if(TARGET plugin_runtime_qt_ui_plugin_sdk)
    add_subdirectory(catalog)
    add_subdirectory(workspace)
    add_library(plugin_runtime_host INTERFACE)
    add_library(PluginRuntime::Host ALIAS plugin_runtime_host)
    target_link_libraries(plugin_runtime_host INTERFACE PluginRuntime::HostLifecycle
        PluginRuntime::HostWorkspace PluginRuntime::HostCatalog PluginRuntime::Replacement)
endif()
