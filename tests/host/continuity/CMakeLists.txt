# 通用文档与可选增强的跨代验收，仅链接可移植 Core。
add_executable(plugin_runtime_host_continuity_tests continuity.cpp)
target_link_libraries(plugin_runtime_host_continuity_tests PRIVATE PluginRuntime::Core)
plugin_runtime_target_defaults(plugin_runtime_host_continuity_tests)
add_test(NAME host.continuity COMMAND plugin_runtime_host_continuity_tests upgrade)
add_test(NAME host.continuity_direct COMMAND plugin_runtime_host_continuity_tests direct)
add_test(NAME host.continuity_cycles COMMAND plugin_runtime_host_continuity_tests cycles)
set_tests_properties(host.continuity host.continuity_direct
    PROPERTIES LABELS "host;continuity;core" TIMEOUT 30)
set_tests_properties(host.continuity_cycles PROPERTIES LABELS "host;continuity;core;stress" TIMEOUT 120)
