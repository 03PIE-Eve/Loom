add_library(plugin_runtime_host_lifecycle STATIC lifecycle.cpp diagnostics.cpp)
add_library(PluginRuntime::HostLifecycle ALIAS plugin_runtime_host_lifecycle)
target_include_directories(plugin_runtime_host_lifecycle PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/contracts/workbench>")
target_link_libraries(plugin_runtime_host_lifecycle PUBLIC PluginRuntime::Core)
plugin_runtime_target_defaults(plugin_runtime_host_lifecycle)
