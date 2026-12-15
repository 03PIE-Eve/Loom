if(CMAKE_SCRIPT_MODE_FILE)
    include("${CMAKE_CURRENT_LIST_DIR}/../module_native_case.cmake")
    message(STATUS "${output}")
    return()
endif()

add_executable(plugin_runtime_mk_lifecycle qt/mk_lifecycle.cpp)
target_link_libraries(plugin_runtime_mk_lifecycle PRIVATE plugin_runtime_extension_module_access
    PluginRuntime::ConfigKernel PluginRuntime::ConfigSession PluginRuntime::ConfigStoreQt
    PluginRuntime::Replacement PluginRuntime::ModuleQt PluginRuntime::Qt Qt5::Core)
target_compile_definitions(plugin_runtime_mk_lifecycle PRIVATE MK_CONTRACT="${PLUGIN_RUNTIME_BUNDLE_CONTRACT}")
plugin_runtime_target_defaults(plugin_runtime_mk_lifecycle)
add_dependencies(plugin_runtime_mk_lifecycle plugin_runtime_mk_fixtures)

foreach(case IN ITEMS baseline disabled simple dynamic failed_activation cancel bad_binding save_conflict index_failure interruption)
    add_test(NAME mk_a.${case} COMMAND "${CMAKE_COMMAND}"
        "-DTEST_EXE=$<TARGET_FILE:plugin_runtime_mk_lifecycle>" "-DCASE=${case}" "-DCASE_TIMEOUT=40"
        "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/mk-package-cases" "-DFIXTURES=${mk_packages}"
        -P "${CMAKE_CURRENT_LIST_FILE}")
    set_tests_properties(mk_a.${case} PROPERTIES LABELS "mk_a;module;qt;replacement_operation" TIMEOUT 50)
endforeach()
