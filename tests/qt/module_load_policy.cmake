function(plugin_runtime_load_policy_fixture name id version)
    add_library(plugin_runtime_fixture_policy_${name} MODULE
        "${PROJECT_SOURCE_DIR}/tests/fixtures/module_fixture.c"
        "${PROJECT_SOURCE_DIR}/tests/fixtures/business_fixture.c")
    plugin_runtime_abi_test_defaults(plugin_runtime_fixture_policy_${name})
    target_compile_definitions(plugin_runtime_fixture_policy_${name} PRIVATE
        PLUGIN_RUNTIME_MODULE_EXPORTS PLUGIN_RUNTIME_ABI_EXPORTS FIXTURE_EXPLICIT_UNLOAD
        FIXTURE_ID="${id}" FIXTURE_VERSION="${version}" ${ARGN})
    set_target_properties(plugin_runtime_fixture_policy_${name} PROPERTIES PREFIX ""
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/load-policy-fixtures"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/load-policy-fixtures")
endfunction()
plugin_runtime_load_policy_fixture(explicit org.pluginruntime.policy 1.0.0)
plugin_runtime_load_policy_fixture(next org.pluginruntime.policy 2.0.0)
plugin_runtime_load_policy_fixture(blocking org.pluginruntime.policy.blocking 1.0.0 FIXTURE_BLOCKING)
plugin_runtime_load_policy_fixture(flags org.pluginruntime.policy 1.0.0 FIXTURE_BAD_FLAGS)
plugin_runtime_load_policy_fixture(minor org.pluginruntime.policy 1.0.0 FIXTURE_BAD_MINOR)

add_executable(plugin_runtime_module_load_policy_tests "${PROJECT_SOURCE_DIR}/tests/qt/module_load_policy.cpp")
target_link_libraries(plugin_runtime_module_load_policy_tests PRIVATE PluginRuntime::ModuleNative Qt5::Core)
plugin_runtime_target_defaults(plugin_runtime_module_load_policy_tests)
add_dependencies(plugin_runtime_module_load_policy_tests plugin_runtime_fixture_business plugin_runtime_fixture_bad_flags
    plugin_runtime_fixture_policy_explicit plugin_runtime_fixture_policy_next plugin_runtime_fixture_policy_blocking
    plugin_runtime_fixture_policy_flags plugin_runtime_fixture_policy_minor)
foreach(case IN ITEMS approved resident capable_resident wire unauthorized wrong_id wrong_hash invalid_entry
    tampered_preview legacy_reject legacy_flags explicit_flags explicit_minor reuse immutable_resident
    immutable_approved alias_resident alias_approved candidates same_hash_copy threads reentry)
    add_test(NAME p5.load_policy_${case} COMMAND "${CMAKE_COMMAND}"
        "-DTEST_EXE=$<TARGET_FILE:plugin_runtime_module_load_policy_tests>" "-DCASE=${case}"
        "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/load-policy-cases"
        "-DFIXTURES=$<TARGET_FILE:plugin_runtime_fixture_business>;$<TARGET_FILE:plugin_runtime_fixture_policy_explicit>;$<TARGET_FILE:plugin_runtime_fixture_policy_next>;$<TARGET_FILE:plugin_runtime_fixture_policy_blocking>;$<TARGET_FILE:plugin_runtime_fixture_bad_flags>;$<TARGET_FILE:plugin_runtime_fixture_policy_flags>;$<TARGET_FILE:plugin_runtime_fixture_policy_minor>"
        -P "${PROJECT_SOURCE_DIR}/tests/module_native_case.cmake")
    set_tests_properties(p5.load_policy_${case} PROPERTIES LABELS "p5;module;native;load_policy" TIMEOUT 25)
endforeach()
