# 各包单独链接公开 Qt SDK。只有增强包引用文档与提供者两侧的契约。
include("${PROJECT_SOURCE_DIR}/cmake/PluginRuntimePlugin.cmake")
set(PluginRuntime_VERSION "${PLUGIN_RUNTIME_SDK_VERSION}")
set(PluginRuntime_SDK_RUNTIME "${CMAKE_MSVC_RUNTIME_LIBRARY}")
set(writer "${PROJECT_SOURCE_DIR}/cmake/WriteExtensionPackage.cmake")

function(add_sample name version)
    set(fixture plugin_runtime_live_${name}_${version})
    set(module_id org.loom.test.${name})
    plugin_runtime_add_qt_plugin(${fixture} SOURCE fixture.cpp SOURCES "${name}.cpp"
        MODULE_ID "${module_id}" PLUGIN_ID "${module_id}" MODULE_VERSION "${version}.0.0")
    target_compile_definitions(${fixture} PRIVATE LIVE_VERSION=${version})
    plugin_runtime_target_defaults(${fixture})
    set(contracts "${PLUGIN_RUNTIME_BUNDLE_CONTRACT}")
    if(name STREQUAL "provider" AND version EQUAL 2)
        # 同一份 B 的 DLL 和清单仅改变工作台契约，避免以损坏包或未知工厂冒充版本拒绝。
        math(EXPR incompatible "${PLUGIN_RUNTIME_BUNDLE_CONTRACT} + 1")
        list(APPEND contracts "${incompatible}")
    endif()
    set(package_json "${CMAKE_CURRENT_SOURCE_DIR}/${name}.json")
    foreach(contract IN LISTS contracts)
        set(archive "${name}")
        if(NOT contract EQUAL PLUGIN_RUNTIME_BUNDLE_CONTRACT)
            set(archive "incompatible")
        endif()
        set(package "${CMAKE_CURRENT_BINARY_DIR}/${archive}-${version}.pluginpkg")
        add_custom_command(OUTPUT "${package}"
            COMMAND "${CMAKE_COMMAND}" "-DLIBRARY=$<TARGET_FILE:${fixture}>" "-DPACKAGE_JSON=${package_json}"
                "-DWORKBENCH_VERSION=${PROJECT_VERSION}" "-DWORKBENCH_CONTRACT=${contract}"
                "-DOUTPUT=${package}" -P "${writer}"
            DEPENDS ${fixture} "${package_json}" "${writer}" VERBATIM)
        list(APPEND packages "${package}")
    endforeach()
    set(packages ${packages} PARENT_SCOPE)
endfunction()

set(packages)
add_sample(document 1)
add_sample(enhancement 1)
foreach(version RANGE 1 3)
    add_sample(provider ${version})
endforeach()
add_custom_target(plugin_runtime_live_packages DEPENDS ${packages})
add_dependencies(plugin_runtime_platform_bundle_probe plugin_runtime_live_packages)
target_sources(plugin_runtime_platform_bundle_probe PRIVATE live_update.cpp)

# 同一清单传递运行库和六个制品，避免 Windows 的测试命令行长度随路径和样例数增长。
get_directory_property(probe_args DIRECTORY "${PROJECT_SOURCE_DIR}/app/plugin_workbench"
    DEFINITION bundle_probe_arguments)
get_directory_property(libraries DIRECTORY "${PROJECT_SOURCE_DIR}/app/plugin_workbench"
    DEFINITION bundle_probe_libraries)
list(POP_BACK probe_args)
set(files "${CMAKE_CURRENT_BINARY_DIR}/live-files-$<CONFIG>.txt")
string(JOIN "\n" manifest "${libraries}" ${packages})
file(GENERATE OUTPUT "${files}" CONTENT "${manifest}" NEWLINE_STYLE UNIX)
add_test(NAME host.live_update COMMAND plugin_runtime_platform_bundle_probe --live-update ${probe_args} "${files}")
set_tests_properties(host.live_update PROPERTIES LABELS "platform;windows;integration;host"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 105)
