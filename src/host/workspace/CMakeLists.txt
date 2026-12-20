add_library(plugin_runtime_host_workspace STATIC workspace.cpp workspace_purge.cpp workspace_snapshot.cpp workspace_lifecycle.cpp workspace_transaction.cpp workspace_suite.cpp)
add_library(PluginRuntime::HostWorkspace ALIAS plugin_runtime_host_workspace)
target_include_directories(plugin_runtime_host_workspace PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/contracts/workbench>"
    PRIVATE "${PROJECT_SOURCE_DIR}/src/loader")
target_link_libraries(plugin_runtime_host_workspace PUBLIC PluginRuntime::HostLifecycle PluginRuntime::ConfigSession
    PluginRuntime::ConfigKernel PluginRuntime::ConfigFileQt PluginRuntime::Qt PluginRuntime::ExtensionPackage)
target_compile_definitions(plugin_runtime_host_workspace PRIVATE PLUGIN_RUNTIME_BUNDLE_CONTRACT="${PLUGIN_RUNTIME_BUNDLE_CONTRACT}")
plugin_runtime_target_defaults(plugin_runtime_host_workspace)

if(BUILD_TESTING)
    add_executable(plugin_runtime_host_workspace_tests workspace_test.cpp)
    target_link_libraries(plugin_runtime_host_workspace_tests PRIVATE PluginRuntime::HostWorkspace)
    plugin_runtime_target_defaults(plugin_runtime_host_workspace_tests)
    add_test(NAME platform.host_workspace COMMAND plugin_runtime_host_workspace_tests)
    set_tests_properties(platform.host_workspace PROPERTIES LABELS "platform;host;workspace" TIMEOUT 25)
endif()

if(BUILD_TESTING)
    add_executable(plugin_runtime_host_suite_tests suite_test.cpp)
    target_link_libraries(plugin_runtime_host_suite_tests PRIVATE PluginRuntime::HostWorkspace)
    plugin_runtime_target_defaults(plugin_runtime_host_suite_tests)
    add_test(NAME platform.host_suite COMMAND plugin_runtime_host_suite_tests)
    set_tests_properties(platform.host_suite PROPERTIES LABELS "platform;host;workspace" TIMEOUT 45)
endif()
