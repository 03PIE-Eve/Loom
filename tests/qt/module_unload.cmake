function(plugin_runtime_unload_fixture name id body)
    add_library(plugin_runtime_fixture_unload_${name} MODULE
        "${PROJECT_SOURCE_DIR}/tests/fixtures/module_fixture.c"
        "${PROJECT_SOURCE_DIR}/tests/fixtures/module_unload_witness.c"
        "${PROJECT_SOURCE_DIR}/tests/fixtures/${body}" ${ARGN})
    plugin_runtime_abi_test_defaults(plugin_runtime_fixture_unload_${name})
    target_compile_definitions(plugin_runtime_fixture_unload_${name} PRIVATE PLUGIN_RUNTIME_MODULE_EXPORTS PLUGIN_RUNTIME_ABI_EXPORTS
        FIXTURE_EXPLICIT_UNLOAD FIXTURE_ID="${id}")
    set_target_properties(plugin_runtime_fixture_unload_${name} PROPERTIES PREFIX ""
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/unload-fixtures"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/unload-fixtures")
endfunction()
plugin_runtime_unload_fixture(basic org.pluginruntime.business business_fixture.c)
plugin_runtime_unload_fixture(next org.pluginruntime.business business_fixture.c)
target_compile_definitions(plugin_runtime_fixture_unload_next PRIVATE FIXTURE_VERSION="2.0.0")
plugin_runtime_unload_fixture(lifecycle org.pluginruntime.lifecycle lifecycle_fixture.cpp)
plugin_runtime_unload_fixture(services org.pluginruntime.services resource_fixture.c)
target_compile_definitions(plugin_runtime_fixture_unload_services PRIVATE FIXTURE_SERVICES)
plugin_runtime_unload_fixture(state org.pluginruntime.state business_fixture.c "${PROJECT_SOURCE_DIR}/tests/fixtures/business_throw.cpp")
target_compile_definitions(plugin_runtime_fixture_unload_state PRIVATE FIXTURE_STATE)
add_executable(plugin_runtime_module_unload_tests "${PROJECT_SOURCE_DIR}/tests/qt/module_unload.cpp"
    "${PROJECT_SOURCE_DIR}/tests/qt/module_unload_lifetime.cpp"
    "${PROJECT_SOURCE_DIR}/tests/qt/module_unload_reentry.cpp"
    "${PROJECT_SOURCE_DIR}/tests/qt/module_unload_lineage.cpp"
    "${PROJECT_SOURCE_DIR}/tests/qt/module_unload_reader.cpp")
target_link_libraries(plugin_runtime_module_unload_tests PRIVATE PluginRuntime::ModuleHost PluginRuntime::Qt Qt5::Core)
plugin_runtime_target_defaults(plugin_runtime_module_unload_tests)
add_dependencies(plugin_runtime_module_unload_tests plugin_runtime_fixture_unload_basic plugin_runtime_fixture_unload_lifecycle
    plugin_runtime_fixture_unload_services plugin_runtime_fixture_unload_state plugin_runtime_fixture_policy_flags plugin_runtime_fixture_dependent
    plugin_runtime_fixture_unload_next)
foreach(case IN ITEMS physical file reload resident rejected release_retry external query_failure probe_other
    probe_release_failure reentry seal owner owner_gone last_lease heavy history session instance setup cleanup runtime state
    call worker qobject capture stale_capture cleanup_failure service closed_facade create_reentry
    lineage_candidate lineage_current lineage_reservation lineage_sibling reader)
    add_test(NAME p5.unload_${case} COMMAND "${CMAKE_COMMAND}"
        "-DTEST_EXE=$<TARGET_FILE:plugin_runtime_module_unload_tests>" "-DCASE=${case}"
        "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/unload-cases"
        "-DCASE_TIMEOUT=75"
        "-DFIXTURES=$<TARGET_FILE:plugin_runtime_fixture_unload_basic>;$<TARGET_FILE:plugin_runtime_fixture_unload_lifecycle>;$<TARGET_FILE:plugin_runtime_fixture_unload_services>;$<TARGET_FILE:plugin_runtime_fixture_unload_state>;$<TARGET_FILE:plugin_runtime_fixture_policy_flags>;$<TARGET_FILE:plugin_runtime_fixture_dependent>;$<TARGET_FILE:plugin_runtime_fixture_unload_next>"
        -P "${PROJECT_SOURCE_DIR}/tests/module_native_case.cmake")
    set_tests_properties(p5.unload_${case} PROPERTIES LABELS "p5;module;native;unload" TIMEOUT 90)
endforeach()
