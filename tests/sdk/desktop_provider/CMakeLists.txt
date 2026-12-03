cmake_minimum_required(VERSION 3.21)
project(PluginRuntimeDesktopProviderFixture VERSION 1.0.0 LANGUAGES CXX)

find_package(WorkbenchHost CONFIG REQUIRED)
configure_file(package.json.in package.json @ONLY)
plugin_runtime_add_qt_ui_plugin(external_desktop SOURCE plugin.cpp
    MODULE_ID org.example.pluginruntime.provider PLUGIN_ID example.provider MODULE_VERSION ${PROJECT_VERSION})
target_include_directories(external_desktop PRIVATE "${WorkbenchHost_PRIVATE_INCLUDE_DIR}")
target_link_libraries(external_desktop PRIVATE PluginRuntime::DesktopSdk)
plugin_runtime_add_extension_package(external_desktop PACKAGE_JSON "${CMAKE_CURRENT_BINARY_DIR}/package.json")
