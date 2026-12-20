cmake_minimum_required(VERSION 3.21)
project(LoomPreviousProfile LANGUAGES CXX)

# 独立配置并只链接上一正式版的库。宿主测试不能自己模拟历史安装索引。
find_package(WorkbenchHost 2.2.6 EXACT CONFIG REQUIRED)
if(NOT WorkbenchHost_BUNDLE_CONTRACT STREQUAL "9" OR NOT PluginRuntime_VERSION STREQUAL "1.0.0")
    message(FATAL_ERROR "The migration producer must use contract 9 and PluginRuntime 1.0.0")
endif()
add_executable(previous_profile profile.cpp)
target_compile_features(previous_profile PRIVATE cxx_std_17)
target_compile_options(previous_profile PRIVATE /W4 /permissive- /utf-8)
target_link_libraries(previous_profile PRIVATE WorkbenchHost::HostCatalog WorkbenchHost::ConfigIoQt)

# 两个真实 DLL 没有业务依赖，联装关系由归档中的来源与半开版本范围决定。
foreach(member IN ITEMS entry member)
    plugin_runtime_add_qt_ui_plugin(suite_${member} SOURCE plugin.cpp MODULE_ID org.loom.test.${member}
        PLUGIN_ID loom.test.${member} MODULE_VERSION 1.0.0)
    add_custom_command(TARGET suite_${member} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" "-DLIBRARY=$<TARGET_FILE:suite_${member}>"
            "-DWORKBENCH_VERSION=${WorkbenchHost_VERSION}" "-DWORKBENCH_CONTRACT=${WorkbenchHost_BUNDLE_CONTRACT}"
            "-DPACKAGE_JSON=${CMAKE_CURRENT_SOURCE_DIR}/${member}.json"
            "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${member}.pluginpkg"
            -P "${WorkbenchHost_CMAKE_DIR}/WriteExtensionPackage.cmake"
        VERBATIM)
    set_property(TARGET suite_${member} APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${member}.json")
endforeach()
