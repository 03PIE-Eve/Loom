include_guard(GLOBAL)

# 单独选择测试目标才获得夹具头，不扩大普通插件的包含路径。
add_library(plugin_runtime_testing INTERFACE)
add_library(PluginRuntime::Testing ALIAS plugin_runtime_testing)
target_link_libraries(plugin_runtime_testing INTERFACE PluginRuntime::Core)
target_include_directories(plugin_runtime_testing INTERFACE "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/sdk/testing/include>")

# 源码目标、安装清单和搬迁后的独立消费工程共用示例名单。
set(plugin_runtime_core_demos composition_demo trace_config_demo readiness_demo call_policy_demo)

option(PLUGIN_RUNTIME_INSTALL_SDK "Install the matching shared Windows SDK components" OFF)
if(NOT PLUGIN_RUNTIME_INSTALL_SDK)
    return()
endif()

if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT PLUGIN_RUNTIME_SHARED_CORE)
    message(FATAL_ERROR "PluginRuntime SDK installation requires Windows/MSVC/x64 and PLUGIN_RUNTIME_SHARED_CORE")
endif()
if(CMAKE_CONFIGURATION_TYPES OR NOT CMAKE_BUILD_TYPE MATCHES "^(Debug|Release)$")
    message(FATAL_ERROR "PluginRuntime SDK installation requires a single Debug or Release configuration")
endif()
set(plugin_runtime_sdk_runtime "MultiThreadedDLL")
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(plugin_runtime_sdk_runtime "MultiThreadedDebugDLL")
endif()
if(DEFINED CMAKE_MSVC_RUNTIME_LIBRARY AND NOT CMAKE_MSVC_RUNTIME_LIBRARY STREQUAL "${plugin_runtime_sdk_runtime}"
   AND NOT CMAKE_MSVC_RUNTIME_LIBRARY STREQUAL "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    message(FATAL_ERROR "PluginRuntime SDK installation requires the matching dynamic MSVC CRT (/MD or /MDd)")
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
set(plugin_runtime_sdk_cmake_dir "${CMAKE_INSTALL_LIBDIR}/cmake/PluginRuntime")
configure_file("${CMAKE_CURRENT_LIST_DIR}/WorkbenchHostReleaseContract.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/WorkbenchHostReleaseContract.cmake" @ONLY)
target_include_directories(plugin_runtime_core PUBLIC "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
function(plugin_runtime_install_sdk_targets group)
    set(targets)
    foreach(pair IN LISTS ARGN)
        string(REPLACE "," ";" fields "${pair}")
        list(GET fields 0 target)
        list(GET fields 1 exported_name)
        set_target_properties(${target} PROPERTIES EXPORT_NAME "${exported_name}")
        list(APPEND targets "${target}")
    endforeach()
    install(TARGETS ${targets} EXPORT PluginRuntime${group}Targets RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}" ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
    install(EXPORT PluginRuntime${group}Targets NAMESPACE PluginRuntime:: DESTINATION "${plugin_runtime_sdk_cmake_dir}")
endfunction()

plugin_runtime_install_sdk_targets(Core "plugin_runtime_core,Core")
set(testing_include "${CMAKE_INSTALL_INCLUDEDIR}/PluginRuntimeTesting")
target_include_directories(plugin_runtime_testing INTERFACE "$<INSTALL_INTERFACE:${testing_include}>")
install(DIRECTORY "${PROJECT_SOURCE_DIR}/sdk/testing/include/" DESTINATION "${testing_include}")
plugin_runtime_install_sdk_targets(Testing "plugin_runtime_testing,Testing")
if(TARGET plugin_runtime_qt_plugin_sdk)
    plugin_runtime_install_sdk_targets(Qt "plugin_runtime_qt,Qt" "plugin_runtime_qt_plugin_sdk,QtPluginSdk")
endif()
if(TARGET plugin_runtime_qt_ui_plugin_sdk)
    plugin_runtime_install_sdk_targets(Ui "plugin_runtime_ui,Ui" "plugin_runtime_qt_ui_plugin_sdk,QtUiPluginSdk" "plugin_runtime_desktop_sdk,DesktopSdk")
endif()
install(DIRECTORY "${PROJECT_SOURCE_DIR}/sdk/include/" DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
configure_package_config_file("${CMAKE_CURRENT_LIST_DIR}/PluginRuntimeConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/PluginRuntimeConfig.cmake" INSTALL_DESTINATION "${plugin_runtime_sdk_cmake_dir}")
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/PluginRuntimeConfigVersion.cmake"
    VERSION "${PLUGIN_RUNTIME_SDK_VERSION}" COMPATIBILITY ExactVersion)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/PluginRuntimeConfig.cmake" "${CMAKE_CURRENT_BINARY_DIR}/PluginRuntimeConfigVersion.cmake"
    "${CMAKE_CURRENT_LIST_DIR}/PluginRuntimePlugin.cmake" "${CMAKE_CURRENT_LIST_DIR}/QtPluginContract.cmake"
    "${CMAKE_CURRENT_LIST_DIR}/ModuleIdentity.cmake" "${CMAKE_CURRENT_LIST_DIR}/WriteExtensionPackage.cmake"
    "${CMAKE_CURRENT_LIST_DIR}/PluginRuntimeExtensionRelease.cmake" "${CMAKE_CURRENT_LIST_DIR}/WriteExtensionRelease.cmake"
    "${CMAKE_CURRENT_LIST_DIR}/WriteModuleManifest.cmake" "${CMAKE_CURRENT_LIST_DIR}/BundledService.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/WorkbenchHostReleaseContract.cmake"
    "${CMAKE_CURRENT_LIST_DIR}/BundledService.cpp.in" DESTINATION "${plugin_runtime_sdk_cmake_dir}")
set(plugin_runtime_sdk_share "${CMAKE_INSTALL_DATADIR}/PluginRuntime")
configure_file("${PROJECT_SOURCE_DIR}/sdk/templates/core-demo/CMakeLists.txt.in" "sdk-core-demo/CMakeLists.txt" @ONLY)
list(TRANSFORM plugin_runtime_core_demos PREPEND "${PROJECT_SOURCE_DIR}/examples/runtime/"
    OUTPUT_VARIABLE plugin_runtime_demo_sources)
list(TRANSFORM plugin_runtime_demo_sources APPEND ".cpp")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/sdk-core-demo/CMakeLists.txt"
    "${PROJECT_SOURCE_DIR}/examples/runtime/trace_buffer.hpp" ${plugin_runtime_demo_sources}
    DESTINATION "${plugin_runtime_sdk_share}/examples/runtime")
if(NOT TARGET plugin_runtime_qt_ui_plugin_sdk)
    return()
endif()
set(plugin_runtime_template "${PROJECT_SOURCE_DIR}/sdk/templates/qt-ui-plugin")
configure_file("${plugin_runtime_template}/CMakeLists.txt.in" "sdk-template/CMakeLists.txt" @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/sdk-template/CMakeLists.txt" "${plugin_runtime_template}/plugin.cpp"
    "${plugin_runtime_template}/README.md" "${plugin_runtime_template}/package.json" DESTINATION "${plugin_runtime_sdk_share}/templates/qt-ui-plugin")
set(desktop_template "${PROJECT_SOURCE_DIR}/sdk/templates/desktop")
configure_file("${desktop_template}/CMakeLists.txt.in" "desktop-template/CMakeLists.txt" @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/desktop-template/CMakeLists.txt" "${desktop_template}/plugin.cpp"
    "${desktop_template}/package.json" "${desktop_template}/README.md" DESTINATION "${plugin_runtime_sdk_share}/templates/desktop")

# 延续原有指南入口，同时让指南与声明中的相对链接在安装前缀内可以离线阅读。
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/sdk-consumer.md" CONTENT
    "# PluginRuntime Qt 插件 SDK\n\n[外部插件开发指南](docs/sdk-consumer.md) · [第三方声明](THIRD_PARTY_NOTICES.md)\n")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/sdk-consumer.md" "${PROJECT_SOURCE_DIR}/LICENSE" "${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
    DESTINATION "${plugin_runtime_sdk_share}")
install(FILES "${PROJECT_SOURCE_DIR}/docs/sdk-consumer.md" DESTINATION "${plugin_runtime_sdk_share}/docs")
foreach(component IN ITEMS libyaml miniz)
    install(FILES "${PROJECT_SOURCE_DIR}/third_party/${component}/LICENSE" "${PROJECT_SOURCE_DIR}/third_party/${component}/UPSTREAM.md"
        DESTINATION "${plugin_runtime_sdk_share}/third_party/${component}")
endforeach()
# The full shell shares the exact product's bootstrap and configuration types.
# Keep these build dependencies outside the business SDK's target export.
set(plugin_runtime_workbench_cmake_dir "${CMAKE_INSTALL_LIBDIR}/cmake/WorkbenchHost")
set(plugin_runtime_workbench_private_includes "${plugin_runtime_sdk_share}/workbench/include")
install(FILES "${PROJECT_SOURCE_DIR}/tools/sync-plugin-release.ps1"
    "${PROJECT_SOURCE_DIR}/tools/publish-plugin-release.ps1"
    "${PROJECT_SOURCE_DIR}/tools/plugin-release-notes.ps1"
    "${PROJECT_SOURCE_DIR}/tools/install-release-msvc.ps1"
    DESTINATION "${plugin_runtime_sdk_share}/workbench/tools")
install(DIRECTORY "${PROJECT_SOURCE_DIR}/contracts/workbench/" DESTINATION "${plugin_runtime_workbench_private_includes}"
    FILES_MATCHING PATTERN "*.hpp")
install(FILES "${PROJECT_SOURCE_DIR}/src/ui/contribution_backend_p.hpp" DESTINATION "${plugin_runtime_workbench_private_includes}")
install(FILES "${PROJECT_SOURCE_DIR}/src/extensions/include/plugin_runtime/extensions/catalog.hpp"
    DESTINATION "${plugin_runtime_workbench_private_includes}/plugin_runtime/extensions")
install(FILES "${PROJECT_SOURCE_DIR}/src/host/workspace/include/plugin_runtime/host/workspace.hpp"
    "${PROJECT_SOURCE_DIR}/src/host/workspace/include/plugin_runtime/host/workspace_purge.hpp"
    "${PROJECT_SOURCE_DIR}/src/host/lifecycle/lifecycle.hpp"
    "${PROJECT_SOURCE_DIR}/src/host/lifecycle/diagnostics.hpp"
    DESTINATION "${plugin_runtime_workbench_private_includes}/plugin_runtime/host")
install(FILES "${PROJECT_SOURCE_DIR}/src/extensions/package_p.hpp"
    DESTINATION "${plugin_runtime_workbench_private_includes}")
install(FILES "${CMAKE_BINARY_DIR}/bin/system/packages/messages.en.json"
    DESTINATION "${CMAKE_INSTALL_BINDIR}/system/packages")
set_target_properties(plugin_runtime_config_session PROPERTIES EXPORT_NAME ConfigSession)
set_target_properties(plugin_runtime_config_io_qt PROPERTIES EXPORT_NAME ConfigIoQt)
set_target_properties(plugin_runtime_config_kernel PROPERTIES EXPORT_NAME ConfigKernel)
set_target_properties(plugin_runtime_config_store_qt PROPERTIES EXPORT_NAME ConfigStoreQt)
set_target_properties(plugin_runtime_extension_package PROPERTIES EXPORT_NAME ExtensionPackage)
# 管理器的独立测试可装配真实宿主。实现目标只随 WorkbenchHost 提供。
set_target_properties(plugin_runtime_host_lifecycle PROPERTIES EXPORT_NAME HostLifecycle)
set_target_properties(plugin_runtime_host_workspace PROPERTIES EXPORT_NAME HostWorkspace)
target_include_directories(plugin_runtime_host_lifecycle INTERFACE "$<INSTALL_INTERFACE:${plugin_runtime_workbench_private_includes}>")
target_include_directories(plugin_runtime_host_workspace INTERFACE "$<INSTALL_INTERFACE:${plugin_runtime_workbench_private_includes}>")
target_include_directories(plugin_runtime_extension_package INTERFACE "$<INSTALL_INTERFACE:${plugin_runtime_workbench_private_includes}>")
install(TARGETS plugin_runtime_config_session plugin_runtime_config_io_qt plugin_runtime_config_coordinator plugin_runtime_config_definitions
    plugin_runtime_config_store plugin_runtime_config_file_qt plugin_runtime_config_store_qt plugin_runtime_config_yaml plugin_runtime_loader plugin_runtime_libyaml plugin_runtime_config_kernel
    plugin_runtime_extension_package plugin_runtime_zip_reader plugin_runtime_module_install plugin_runtime_module_qt_preflight plugin_runtime_module_preflight plugin_runtime_module
    plugin_runtime_host_workspace plugin_runtime_host_catalog plugin_runtime_host_lifecycle
    EXPORT WorkbenchHostTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}/WorkbenchHost")
install(EXPORT WorkbenchHostTargets NAMESPACE WorkbenchHost:: DESTINATION "${plugin_runtime_workbench_cmake_dir}")
configure_package_config_file("${CMAKE_CURRENT_LIST_DIR}/WorkbenchHostConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/WorkbenchHostConfig.cmake" INSTALL_DESTINATION "${plugin_runtime_workbench_cmake_dir}"
    PATH_VARS plugin_runtime_workbench_private_includes plugin_runtime_sdk_cmake_dir CMAKE_INSTALL_BINDIR)
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/WorkbenchHostConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}" COMPATIBILITY ExactVersion)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/WorkbenchHostConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/WorkbenchHostConfigVersion.cmake" DESTINATION "${plugin_runtime_workbench_cmake_dir}")
