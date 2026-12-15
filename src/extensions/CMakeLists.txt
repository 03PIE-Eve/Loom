configure_file(i18n/messages.en.json "${CMAKE_BINARY_DIR}/bin/system/packages/messages.en.json" COPYONLY)

set(miniz_root "${PROJECT_SOURCE_DIR}/third_party/miniz")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/miniz_export.h" "#pragma once\n#define MINIZ_EXPORT\n")
add_library(plugin_runtime_zip_reader STATIC "${miniz_root}/miniz.c" "${miniz_root}/miniz_tinfl.c" "${miniz_root}/miniz_zip.c")
target_include_directories(plugin_runtime_zip_reader PUBLIC "$<BUILD_INTERFACE:${miniz_root}>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>")
target_compile_definitions(plugin_runtime_zip_reader PUBLIC MINIZ_NO_STDIO MINIZ_NO_DEFLATE_APIS MINIZ_NO_ZLIB_COMPATIBLE_NAMES)

add_library(plugin_runtime_extension_package STATIC package.cpp reclaim.cpp)
add_library(PluginRuntime::ExtensionPackage ALIAS plugin_runtime_extension_package)
target_include_directories(plugin_runtime_extension_package PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
    PRIVATE "${PROJECT_SOURCE_DIR}/src/module" "${PROJECT_SOURCE_DIR}/contracts/workbench")
target_link_libraries(plugin_runtime_extension_package PUBLIC PluginRuntime::Core Qt5::Core PRIVATE PluginRuntime::ModuleInstall PluginRuntime::ModuleQtPreflight plugin_runtime_zip_reader)
plugin_runtime_target_defaults(plugin_runtime_extension_package)

if(BUILD_TESTING)
    add_executable(plugin_runtime_package_message_tests "${PROJECT_SOURCE_DIR}/tests/qt/extension_package_messages.cpp")
    target_include_directories(plugin_runtime_package_message_tests PRIVATE "${PROJECT_SOURCE_DIR}/contracts/workbench")
    target_link_libraries(plugin_runtime_package_message_tests PRIVATE PluginRuntime::ExtensionPackage)
    plugin_runtime_target_defaults(plugin_runtime_package_message_tests)
    add_test(NAME extensions.independent_messages COMMAND plugin_runtime_package_message_tests)
    set_tests_properties(extensions.independent_messages PROPERTIES LABELS "extensions;qt" TIMEOUT 15)
    if(TARGET plugin_runtime_qt_ui_plugin_sdk)
        include("${PROJECT_SOURCE_DIR}/cmake/PluginRuntimePlugin.cmake")
        set(PluginRuntime_VERSION "${PLUGIN_RUNTIME_SDK_VERSION}")
        set(PluginRuntime_SDK_RUNTIME "${CMAKE_MSVC_RUNTIME_LIBRARY}")
        plugin_runtime_add_qt_ui_plugin(plugin_runtime_companion_fixture
            SOURCE "${PROJECT_SOURCE_DIR}/sdk/templates/qt-ui-plugin/plugin.cpp"
            MODULE_ID org.example.root PLUGIN_ID example.root MODULE_VERSION 1.2.3)
        add_executable(plugin_runtime_package_companion_tests "${PROJECT_SOURCE_DIR}/tests/qt/extension_package_companions.cpp")
        target_link_libraries(plugin_runtime_package_companion_tests PRIVATE PluginRuntime::ExtensionPackage)
        plugin_runtime_target_defaults(plugin_runtime_package_companion_tests)
        add_dependencies(plugin_runtime_package_companion_tests plugin_runtime_companion_fixture)
        add_test(NAME extensions.package_companions COMMAND plugin_runtime_package_companion_tests
            "${CMAKE_COMMAND}" "${PROJECT_SOURCE_DIR}/cmake/WriteExtensionPackage.cmake"
            "$<TARGET_FILE:plugin_runtime_companion_fixture>" "${PROJECT_VERSION}" "${PLUGIN_RUNTIME_BUNDLE_CONTRACT}")
        set_tests_properties(extensions.package_companions PROPERTIES LABELS "extensions;qt" TIMEOUT 45)
    endif()
endif()

if(TARGET plugin_runtime_qt_ui_plugin_sdk)
    add_library(plugin_runtime_extension_module_access STATIC qt_module.cpp)
    target_include_directories(plugin_runtime_extension_module_access PRIVATE "${PROJECT_SOURCE_DIR}/src/module")
    target_link_libraries(plugin_runtime_extension_module_access PUBLIC PluginRuntime::ExtensionPackage PluginRuntime::ModuleQt)
    plugin_runtime_target_defaults(plugin_runtime_extension_module_access)
endif()
