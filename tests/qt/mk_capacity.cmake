# The native runner owns the temporary tree until the process releases its pinned DLLs.
if(CMAKE_SCRIPT_MODE_FILE)
    include("${CMAKE_CURRENT_LIST_DIR}/../module_native_case.cmake")
    message(STATUS "${output}")
    return()
endif()

option(PLUGIN_RUNTIME_MK_CAPACITY "Build real Qt generations up to the process catalog limit" OFF)
add_executable(plugin_runtime_mk_capacity qt/mk_capacity.cpp)
target_link_libraries(plugin_runtime_mk_capacity PRIVATE PluginRuntime::Replacement PluginRuntime::ModuleQt
    PluginRuntime::Qt Qt5::Core Psapi)
plugin_runtime_target_defaults(plugin_runtime_mk_capacity)

function(mk_capacity_tests)
    set(case capacity_smoke)
    set(fixtures plugin_runtime_candidate_qt_rejected plugin_runtime_qt_state_fixture
        plugin_runtime_qt_state_next_fixture)
    if(PLUGIN_RUNTIME_MK_CAPACITY)
        set(case capacity)
        # Keep the state schema at v3 after the first migration. Each version has its own
        # embedded Qt metadata, so these are genuinely distinct builds of the same plugin.
        plugin_runtime_qt_toolchain_json(toolchain)
        set(source "${PROJECT_SOURCE_DIR}/tests/fixtures/qt_state.cpp")
        foreach(version RANGE 3 64)
            set(dir "${CMAKE_CURRENT_BINARY_DIR}/mk-capacity/${version}/$<CONFIG>")
            set(target plugin_runtime_mk_version_${version})
            file(GENERATE OUTPUT "${dir}/qt_metadata.json"
                CONTENT "{\"moduleId\":\"org.pluginruntime.qt.example\",\"moduleVersion\":\"${version}.0.0\",\"plugins\":[\"org.pluginruntime.qt.page\",\"org.pluginruntime.qt.settings\"],\"toolchain\":${toolchain}}")
            add_custom_command(OUTPUT "${dir}/qt_state.moc"
                COMMAND Qt5::moc "-I${dir}" ${qt_business_moc_includes} "-DFIXTURE_STATE_VERSION=3"
                    "${source}" -o "${dir}/qt_state.moc"
                DEPENDS "${source}" "${dir}/qt_metadata.json"
                    "${PROJECT_SOURCE_DIR}/sdk/include/plugin_runtime/module/qt_plugin.hpp"
                    "${PROJECT_SOURCE_DIR}/sdk/include/plugin_runtime/module/qt_state_plugin.hpp" VERBATIM)
            add_library(${target} MODULE "${source}" "${dir}/qt_state.moc")
            target_include_directories(${target} PRIVATE "${dir}")
            target_compile_definitions(${target} PRIVATE FIXTURE_STATE_VERSION=3)
            target_link_libraries(${target} PRIVATE PluginRuntime::QtPluginSdk)
            set_target_properties(${target} PROPERTIES PREFIX "" RUNTIME_OUTPUT_DIRECTORY "${dir}"
                LIBRARY_OUTPUT_DIRECTORY "${dir}")
            plugin_runtime_target_defaults(${target})
            list(APPEND fixtures ${target})
        endforeach()
    endif()
    add_dependencies(plugin_runtime_mk_capacity ${fixtures})
    set(paths)
    foreach(target IN LISTS fixtures)
        list(APPEND paths "$<TARGET_FILE:${target}>")
    endforeach()
    add_test(NAME mk_a.qt_${case} COMMAND "${CMAKE_COMMAND}"
        "-DTEST_EXE=$<TARGET_FILE:plugin_runtime_mk_capacity>" "-DCASE=${case}" "-DCASE_TIMEOUT=120"
        "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/mk-capacity-cases" "-DFIXTURES=${paths}"
        -P "${CMAKE_CURRENT_FUNCTION_LIST_FILE}")
    set_tests_properties(mk_a.qt_${case} PROPERTIES LABELS "mk_a;module;qt;replacement_operation" TIMEOUT 135)
endfunction()
mk_capacity_tests()
