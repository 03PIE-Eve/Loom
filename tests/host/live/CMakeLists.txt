# 用与外部业务插件相同的 SDK 工厂和写包器构建三个真实的驻留映像。
include("${PROJECT_SOURCE_DIR}/cmake/PluginRuntimePlugin.cmake")
set(PluginRuntime_VERSION "${PLUGIN_RUNTIME_SDK_VERSION}")
set(PluginRuntime_SDK_RUNTIME "${CMAKE_MSVC_RUNTIME_LIBRARY}")
set(module_id org.loom.test.live)
set(package_json "${CMAKE_CURRENT_SOURCE_DIR}/package.json")
set(writer "${PROJECT_SOURCE_DIR}/cmake/WriteExtensionPackage.cmake")
set(packages)
foreach(version RANGE 1 3)
    set(fixture plugin_runtime_live_${version})
    plugin_runtime_add_qt_plugin(${fixture} SOURCE fixture.cpp
        MODULE_ID "${module_id}" PLUGIN_ID "${module_id}" MODULE_VERSION "${version}.0.0")
    target_compile_definitions(${fixture} PRIVATE LIVE_VERSION=${version})
    plugin_runtime_target_defaults(${fixture})
    # CTest 在当前构建目录启动探针。只有写包器需要归档的绝对路径。
    set(package "live-${version}.pluginpkg")
    add_custom_command(OUTPUT "${package}"
        COMMAND "${CMAKE_COMMAND}" "-DLIBRARY=$<TARGET_FILE:${fixture}>" "-DPACKAGE_JSON=${package_json}"
            "-DWORKBENCH_VERSION=${PROJECT_VERSION}" "-DWORKBENCH_CONTRACT=${PLUGIN_RUNTIME_BUNDLE_CONTRACT}"
            "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${package}" -P "${writer}"
        DEPENDS ${fixture} "${package_json}" "${writer}" VERBATIM)
    list(APPEND packages "${package}")
endforeach()
add_custom_target(plugin_runtime_live_packages DEPENDS ${packages})
add_dependencies(plugin_runtime_platform_bundle_probe plugin_runtime_live_packages)
target_sources(plugin_runtime_platform_bundle_probe PRIVATE live_update.cpp)

# 复用登录会话隔离、预装角色、独立数据目录和冷启动流程。额外归档由探针复制到临时安装目录。
get_directory_property(probe_args DIRECTORY "${PROJECT_SOURCE_DIR}/app/plugin_workbench"
    DEFINITION bundle_probe_arguments)
add_test(NAME host.live_update COMMAND plugin_runtime_platform_bundle_probe --live-update ${probe_args} ${packages})
set_tests_properties(host.live_update PROPERTIES LABELS "platform;windows;integration;host"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 105)
