add_test(NAME sdk.manifest_identity COMMAND "${CMAKE_COMMAND}"
    "-DPLUGIN_RUNTIME_CMAKE_DIR=${PROJECT_SOURCE_DIR}/cmake" -P "${CMAKE_CURRENT_SOURCE_DIR}/manifest_identity.cmake")
set_tests_properties(sdk.manifest_identity PROPERTIES LABELS sdk)

configure_file(stage_consumer_sdk.cmake.in stage_consumer_sdk.cmake @ONLY)
add_test(NAME sdk.installed_core_consumer COMMAND "${CMAKE_COMMAND}"
    "-DHOST_BUILD=${CMAKE_BINARY_DIR}"
    "-DHOST_GENERATOR=${CMAKE_GENERATOR}"
    "-DHOST_CONFIG=$<CONFIG>"
    "-DHOST_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
    "-DHOST_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
    "-DHOST_LINKER=${CMAKE_LINKER}"
    "-DCORE_DLL=$<TARGET_FILE_NAME:PluginRuntime::Core>"
    "-DCORE_DEMOS=${plugin_runtime_core_demos}"
    "-DHOST_SDK_VERSION=${PLUGIN_RUNTIME_SDK_VERSION}"
    "-DSDK_CMAKE_DIR=${plugin_runtime_sdk_cmake_dir}"
    "-DSDK_SHARE_DIR=${plugin_runtime_sdk_share}"
    "-DSTAGE_SDK_SCRIPT=${CMAKE_CURRENT_BINARY_DIR}/stage_consumer_sdk.cmake"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/installed_core_consumer.cmake")
set_tests_properties(sdk.installed_core_consumer PROPERTIES LABELS "sdk;core" TIMEOUT 120)

if(TARGET plugin_runtime_module_host)
    add_executable(plugin_runtime_sdk_native_tests installed_native.cpp)
    target_link_libraries(plugin_runtime_sdk_native_tests PRIVATE PluginRuntime::ModuleHost PluginRuntime::ModuleNative Qt5::Core)
    plugin_runtime_target_defaults(plugin_runtime_sdk_native_tests)
    add_test(NAME sdk.installed_native_consumer COMMAND "${CMAKE_COMMAND}"
        "-DHOST_BUILD=${CMAKE_BINARY_DIR}"
        "-DHOST_GENERATOR=${CMAKE_GENERATOR}"
        "-DHOST_CONFIG=$<CONFIG>"
        "-DHOST_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
        "-DHOST_C_COMPILER=${CMAKE_C_COMPILER}"
        "-DSDK_INCLUDE_DIR=${CMAKE_INSTALL_INCLUDEDIR}"
        "-DSTAGE_SDK_SCRIPT=${CMAKE_CURRENT_BINARY_DIR}/stage_consumer_sdk.cmake"
        "-DTEST_EXE=$<TARGET_FILE:plugin_runtime_sdk_native_tests>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/installed_native_consumer.cmake")
    set_tests_properties(sdk.installed_native_consumer PROPERTIES LABELS "sdk;module;native;abi" TIMEOUT 120)
endif()

if(NOT TARGET plugin_runtime_qt_ui_plugin_sdk)
    return()
endif()

if(WIN32)
    add_executable(plugin_runtime_sdk_local_data_tests local_data_files.cpp)
    target_link_libraries(plugin_runtime_sdk_local_data_tests PRIVATE PluginRuntime::Qt Qt5::Core)
    plugin_runtime_target_defaults(plugin_runtime_sdk_local_data_tests)
    add_test(NAME sdk.local_data_files COMMAND plugin_runtime_sdk_local_data_tests)
    set_tests_properties(sdk.local_data_files PROPERTIES LABELS "sdk;qt" TIMEOUT 20)
endif()

add_test(NAME sdk.workbench_prefix COMMAND "${CMAKE_COMMAND}"
    "-DHOST_BUILD=${CMAKE_BINARY_DIR}"
    "-DHOST_GENERATOR=${CMAKE_GENERATOR}"
    "-DHOST_CONFIG=$<CONFIG>"
    "-DHOST_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
    "-DHOST_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
    "-DHOST_QT_DIR=${Qt5_DIR}"
    "-DQT_PREFLIGHT=$<TARGET_FILE:plugin_runtime_module_qt_preflight_tests>"
    "-DSDK_SHARE_DIR=${plugin_runtime_sdk_share}"
    "-DHOST_CONTRACT=${PLUGIN_RUNTIME_BUNDLE_CONTRACT}" "-DHOST_VERSION=${PROJECT_VERSION}"
    "-DSTAGE_SDK_SCRIPT=${CMAKE_CURRENT_BINARY_DIR}/stage_consumer_sdk.cmake"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/workbench_prefix.cmake")
set_tests_properties(sdk.workbench_prefix PROPERTIES LABELS "sdk;module;qt;ui" TIMEOUT 120)

if(TARGET plugin_runtime_external_workbench AND PLUGIN_RUNTIME_TEST_PLUGIN_ASSETS)
    add_executable(plugin_runtime_sdk_consumer_tests installed_consumer.cpp)
    target_link_libraries(plugin_runtime_sdk_consumer_tests PRIVATE plugin_runtime_external_workbench Qt5::Test)
    plugin_runtime_target_defaults(plugin_runtime_sdk_consumer_tests)

    add_executable(plugin_runtime_sdk_desktop_tests desktop_consumer.cpp)
    target_link_libraries(plugin_runtime_sdk_desktop_tests PRIVATE plugin_runtime_external_workbench Qt5::Test)
    plugin_runtime_target_defaults(plugin_runtime_sdk_desktop_tests)

    configure_file(installed_consumer.cmake.in installed_consumer.cmake @ONLY)
    add_test(NAME sdk.installed_qt_consumer COMMAND "${CMAKE_COMMAND}"
        "-DHOST_BUILD=${CMAKE_BINARY_DIR}"
        "-DHOST_GENERATOR=${CMAKE_GENERATOR}"
        "-DHOST_CONFIG=$<CONFIG>"
        "-DHOST_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
        "-DHOST_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
        "-DHOST_QT_DIR=${Qt5_DIR}"
        "-DTEST_EXE=$<TARGET_FILE:plugin_runtime_sdk_consumer_tests>"
        "-DDESKTOP_TEST_EXE=$<TARGET_FILE:plugin_runtime_sdk_desktop_tests>"
        "-DRUNTIME_ROOT=${PLUGIN_RUNTIME_TEST_PLUGIN_ASSETS}"
        "-DOFFSCREEN_PLUGIN=$<TARGET_FILE:Qt5::QOffscreenIntegrationPlugin>"
        "-DRUNTIME_FILES=$<TARGET_FILE:PluginRuntime::Core>;$<TARGET_FILE:PluginRuntime::Qt>;$<TARGET_FILE:PluginRuntime::Ui>;$<TARGET_FILE:Qt5::Core>;$<TARGET_FILE:Qt5::Gui>;$<TARGET_FILE:Qt5::Widgets>;$<TARGET_FILE:Qt5::Test>"
        -P "${CMAKE_CURRENT_BINARY_DIR}/installed_consumer.cmake")
    set_tests_properties(sdk.installed_qt_consumer PROPERTIES LABELS "sdk;module;qt;ui" TIMEOUT 240)
endif()
