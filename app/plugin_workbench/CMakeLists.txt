configure_file("i18n/messages.en.json" "${CMAKE_BINARY_DIR}/bin/system/startup/messages.en.json" COPYONLY)
configure_file("${PLUGIN_RUNTIME_RELEASE_SOURCE_FILE}" "${CMAKE_BINARY_DIR}/bin/system/startup/platform-release.json" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/CHANGELOG.md" "${CMAKE_BINARY_DIR}/bin/system/startup/CHANGELOG.md" COPYONLY)
include("${PROJECT_SOURCE_DIR}/cmake/WorkbenchDistribution.cmake")
read_workbench_distribution("${PLUGIN_RUNTIME_DISTRIBUTION_FILE}")
configure_file(distribution_identity.hpp.in distribution_identity.hpp @ONLY)
foreach(resource IN ITEMS brand.json app-icon.png mark-light.png mark-dark.png)
    configure_file("${PLUGIN_RUNTIME_BRAND_DIR}/${resource}"
        "${CMAKE_BINARY_DIR}/bin/system/branding/${resource}" COPYONLY)
endforeach()

add_library(plugin_runtime_workbench_inputs STATIC desktop_selection.cpp product_profile.cpp bundle_overlays.cpp workspace_source.cpp)
target_include_directories(plugin_runtime_workbench_inputs PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/contracts/workbench"
    PRIVATE "${PROJECT_SOURCE_DIR}/src/module")
target_link_libraries(plugin_runtime_workbench_inputs PUBLIC PluginRuntime::ExtensionPackage PluginRuntime::ConfigFileQt)
plugin_runtime_target_defaults(plugin_runtime_workbench_inputs)

add_executable(plugin_runtime_inspect inspect.cpp)
set_target_properties(plugin_runtime_inspect PROPERTIES OUTPUT_NAME workbench-inspect)
target_link_libraries(plugin_runtime_inspect PRIVATE plugin_runtime_workbench_inputs)
target_compile_definitions(plugin_runtime_inspect PRIVATE PLUGIN_RUNTIME_BUNDLE_CONTRACT="${PLUGIN_RUNTIME_BUNDLE_CONTRACT}")
plugin_runtime_target_defaults(plugin_runtime_inspect)

add_library(plugin_runtime_external_workbench STATIC workbench.cpp installed_update.cpp platform_update.cpp)
target_include_directories(plugin_runtime_external_workbench PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}" "${PROJECT_SOURCE_DIR}/contracts/workbench"
    PRIVATE "${PROJECT_SOURCE_DIR}/src/module" "${PROJECT_SOURCE_DIR}/src/loader" "${PROJECT_SOURCE_DIR}/src/ui")
target_link_libraries(plugin_runtime_external_workbench PUBLIC plugin_runtime_workbench_inputs PluginRuntime::ModuleQt PluginRuntime::ModuleQtPreflight
    PluginRuntime::Ui PluginRuntime::ConfigSession PluginRuntime::ConfigKernel PluginRuntime::ConfigStoreQt plugin_runtime_extension_module_access PRIVATE PluginRuntime::Host bcrypt advapi32)
plugin_runtime_target_defaults(plugin_runtime_external_workbench)
target_compile_definitions(plugin_runtime_external_workbench PRIVATE PLUGIN_RUNTIME_PRODUCT_VERSION="${PROJECT_VERSION}"
    PLUGIN_RUNTIME_BUNDLE_CONTRACT="${PLUGIN_RUNTIME_BUNDLE_CONTRACT}")
add_executable(plugin_runtime_workbench WIN32 main.cpp brand.cpp uninstall_data.cpp)
target_include_directories(plugin_runtime_workbench PRIVATE "${PROJECT_SOURCE_DIR}/src/module")
set_target_properties(plugin_runtime_workbench PROPERTIES OUTPUT_NAME workbench)
target_compile_definitions(plugin_runtime_workbench PRIVATE PLUGIN_RUNTIME_PRODUCT_VERSION="${PROJECT_VERSION}")
target_link_libraries(plugin_runtime_workbench PRIVATE plugin_runtime_external_workbench Qt5::WinMain)
add_executable(plugin_runtime_platform_update WIN32 platform_update_helper.cpp)
set_target_properties(plugin_runtime_platform_update PROPERTIES OUTPUT_NAME workbench-update)
target_link_libraries(plugin_runtime_platform_update PRIVATE bcrypt advapi32 shell32 user32 ole32 uuid)
set_target_properties(plugin_runtime_platform_update PROPERTIES MSVC_RUNTIME_LIBRARY MultiThreaded)
target_link_options(plugin_runtime_platform_update PRIVATE /ENTRY:wWinMainCRTStartup)
plugin_runtime_target_defaults(plugin_runtime_platform_update)
foreach(runtime_target IN ITEMS plugin_runtime_platform_update plugin_runtime_inspect)
    target_include_directories(${runtime_target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
endforeach()
add_dependencies(plugin_runtime_workbench plugin_runtime_platform_update)
if(BUILD_TESTING)
    if(EXISTS "${CMAKE_BINARY_DIR}/workbench-222.cpp")
        add_library(plugin_runtime_previous_workbench STATIC "${CMAKE_BINARY_DIR}/workbench-222.cpp" installed_update.cpp platform_update.cpp)
        target_include_directories(plugin_runtime_previous_workbench PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}" "${PROJECT_SOURCE_DIR}/contracts/workbench"
            PRIVATE "${PROJECT_SOURCE_DIR}/src/module" "${PROJECT_SOURCE_DIR}/src/loader" "${PROJECT_SOURCE_DIR}/src/ui")
        target_link_libraries(plugin_runtime_previous_workbench PUBLIC plugin_runtime_workbench_inputs PluginRuntime::ModuleQt PluginRuntime::ModuleQtPreflight
            PluginRuntime::Ui PluginRuntime::ConfigSession PluginRuntime::ConfigKernel PluginRuntime::ConfigStoreQt plugin_runtime_extension_module_access PRIVATE PluginRuntime::Host bcrypt advapi32)
        plugin_runtime_target_defaults(plugin_runtime_previous_workbench)
        target_compile_definitions(plugin_runtime_previous_workbench PRIVATE PLUGIN_RUNTIME_PRODUCT_VERSION="2.2.2"
            PLUGIN_RUNTIME_BUNDLE_CONTRACT="${PLUGIN_RUNTIME_BUNDLE_CONTRACT}")
    add_executable(plugin_runtime_previous_probe EXCLUDE_FROM_ALL brand.cpp "${PROJECT_SOURCE_DIR}/tests/platform_update/linked_probe.cpp")
    target_link_libraries(plugin_runtime_previous_probe PRIVATE plugin_runtime_previous_workbench)
    plugin_runtime_target_defaults(plugin_runtime_previous_probe)
    endif()
    add_executable(plugin_runtime_linked_probe EXCLUDE_FROM_ALL brand.cpp "${PROJECT_SOURCE_DIR}/tests/platform_update/linked_probe.cpp")
    target_link_libraries(plugin_runtime_linked_probe PRIVATE plugin_runtime_external_workbench)
    plugin_runtime_target_defaults(plugin_runtime_linked_probe)
    add_executable(plugin_runtime_soak_probe EXCLUDE_FROM_ALL "${PROJECT_SOURCE_DIR}/tests/soak/workbench.cpp")
    target_link_libraries(plugin_runtime_soak_probe PRIVATE plugin_runtime_external_workbench)
    plugin_runtime_target_defaults(plugin_runtime_soak_probe)
    add_executable(plugin_runtime_desktop_extension_tests "${PROJECT_SOURCE_DIR}/tests/platform_update/desktop_extensions.cpp")
    target_link_libraries(plugin_runtime_desktop_extension_tests PRIVATE plugin_runtime_external_workbench)
    plugin_runtime_target_defaults(plugin_runtime_desktop_extension_tests)
    add_test(NAME platform.desktop_extensions COMMAND plugin_runtime_desktop_extension_tests)
    set_tests_properties(platform.desktop_extensions PROPERTIES LABELS "platform;windows;desktop" TIMEOUT 15)
    add_executable(workbench_brand_tests "${PROJECT_SOURCE_DIR}/tests/platform_update/brand.cpp" brand.cpp)
    set_target_properties(workbench_brand_tests PROPERTIES AUTOMOC ON)
    target_include_directories(workbench_brand_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(workbench_brand_tests PRIVATE Qt5::Widgets Qt5::Test)
    plugin_runtime_target_defaults(workbench_brand_tests)
    add_test(NAME platform.local_brand COMMAND workbench_brand_tests)
    set_tests_properties(platform.local_brand PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)
    add_executable(workbench_uninstall_data_tests "${PROJECT_SOURCE_DIR}/tests/platform_update/uninstall_data.cpp" uninstall_data.cpp)
    target_include_directories(workbench_uninstall_data_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}"
        "${PROJECT_SOURCE_DIR}/src/module")
    target_link_libraries(workbench_uninstall_data_tests PRIVATE Qt5::Core PluginRuntime::ConfigYaml bcrypt advapi32)
    plugin_runtime_target_defaults(workbench_uninstall_data_tests)
    add_test(NAME platform.configuration_cleanup COMMAND workbench_uninstall_data_tests)
    set_tests_properties(platform.configuration_cleanup PROPERTIES LABELS "platform;windows;uninstaller" TIMEOUT 20)
    add_test(NAME platform.offline_inspection COMMAND "${CMAKE_COMMAND}"
        "-Dinspector=$<TARGET_FILE:plugin_runtime_inspect>" "-Dqt_bin=$<TARGET_FILE_DIR:Qt5::Core>"
        -P "${PROJECT_SOURCE_DIR}/tests/platform_update/offline_inspection.cmake")
    set_tests_properties(platform.offline_inspection PROPERTIES LABELS "platform;windows;inspection" TIMEOUT 20)
    find_program(plugin_runtime_powershell NAMES pwsh powershell REQUIRED)
    add_test(NAME platform.release_asset_acquisition
        COMMAND "${plugin_runtime_powershell}" -NoProfile -ExecutionPolicy Bypass
            -File "${PROJECT_SOURCE_DIR}/tests/prepare_default_plugins.ps1")
    set_tests_properties(platform.release_asset_acquisition PROPERTIES LABELS "platform;release;windows" TIMEOUT 60)
    add_test(NAME platform.release_verification_report
        COMMAND "${plugin_runtime_powershell}" -NoProfile -ExecutionPolicy Bypass
            -File "${PROJECT_SOURCE_DIR}/tests/platform_release_verification.ps1")
    set_tests_properties(platform.release_verification_report PROPERTIES LABELS "platform;release;windows" TIMEOUT 30)
    add_executable(plugin_runtime_platform_handoff_tests "${PROJECT_SOURCE_DIR}/tests/platform_update/handoff.cpp")
    target_include_directories(plugin_runtime_platform_handoff_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(plugin_runtime_platform_handoff_tests PRIVATE Qt5::Core bcrypt advapi32)
    plugin_runtime_target_defaults(plugin_runtime_platform_handoff_tests)
    add_test(NAME platform.update_handoff COMMAND plugin_runtime_platform_handoff_tests)
    set_tests_properties(platform.update_handoff PROPERTIES LABELS "platform;windows;updater" TIMEOUT 20)
    set(PLUGIN_RUNTIME_TEST_PLUGIN_ASSETS "" CACHE PATH "Composed prebuilt runtime root for the optional workbench bundle test")
    if(PLUGIN_RUNTIME_TEST_PLUGIN_ASSETS)
        add_test(NAME platform.generic_payload COMMAND "${CMAKE_COMMAND}"
            "-Druntime=${PLUGIN_RUNTIME_TEST_PLUGIN_ASSETS}" -P "${PROJECT_SOURCE_DIR}/tests/platform_update/generic_payload.cmake")
        set_tests_properties(platform.generic_payload PROPERTIES LABELS "platform;windows;integration" TIMEOUT 20)
        add_test(NAME platform.offline_inspection_staged COMMAND "${CMAKE_COMMAND}"
            "-Dinspector=$<TARGET_FILE:plugin_runtime_inspect>" "-Dqt_bin=$<TARGET_FILE_DIR:Qt5::Core>"
            "-Druntime=${PLUGIN_RUNTIME_TEST_PLUGIN_ASSETS}" -P "${PROJECT_SOURCE_DIR}/tests/platform_update/offline_inspection.cmake")
        set_tests_properties(platform.offline_inspection_staged PROPERTIES LABELS "platform;windows;inspection;integration" TIMEOUT 25)
        add_executable(plugin_runtime_platform_product_plugins_tests "${PROJECT_SOURCE_DIR}/tests/platform_update/product_plugins.cpp")
        target_link_libraries(plugin_runtime_platform_product_plugins_tests PRIVATE plugin_runtime_external_workbench)
        plugin_runtime_target_defaults(plugin_runtime_platform_product_plugins_tests)
        add_test(NAME platform.configured_default_plugins COMMAND plugin_runtime_platform_product_plugins_tests "${PLUGIN_RUNTIME_TEST_PLUGIN_ASSETS}")
        set_tests_properties(platform.configured_default_plugins PROPERTIES LABELS "platform;windows;integration" TIMEOUT 30)
        add_executable(plugin_runtime_platform_bundle_probe
            "${PROJECT_SOURCE_DIR}/tests/platform_update/bundle_probe.cpp"
            "${PROJECT_SOURCE_DIR}/tests/platform_update/staged_notifications.cpp"
            "${PROJECT_SOURCE_DIR}/tests/platform_update/staged_desktop_lifecycle.cpp"
            "${PROJECT_SOURCE_DIR}/tests/platform_update/staged_output_archive.cpp")
        target_link_libraries(plugin_runtime_platform_bundle_probe PRIVATE plugin_runtime_external_workbench Qt5::Test)
        plugin_runtime_target_defaults(plugin_runtime_platform_bundle_probe)
        if(PLUGIN_RUNTIME_SHARED_CORE)
            target_compile_definitions(plugin_runtime_platform_bundle_probe PRIVATE
                PLUGIN_RUNTIME_UI_LIBRARY="$<TARGET_FILE_NAME:plugin_runtime_ui>")
        endif()
        # 运行库清单按配置生成，隔离进程无需继承工作目录或在命令行重复传递构建路径。
        string(JOIN "\n" bundle_probe_libraries
            "$<TARGET_FILE:PluginRuntime::Core>" "$<TARGET_FILE:PluginRuntime::Qt>" "$<TARGET_FILE:PluginRuntime::Ui>"
            "$<TARGET_FILE:Qt5::Core>" "$<TARGET_FILE:Qt5::Gui>"
            "$<TARGET_FILE:Qt5::Widgets>" "$<TARGET_FILE:Qt5::Test>")
        set(bundle_probe_list "${CMAKE_CURRENT_BINARY_DIR}/probe-libraries-$<CONFIG>.txt")
        file(GENERATE OUTPUT "${bundle_probe_list}" CONTENT "${bundle_probe_libraries}" NEWLINE_STYLE UNIX)
        set(bundle_probe_arguments "${PLUGIN_RUNTIME_TEST_PLUGIN_ASSETS}"
            "$<TARGET_FILE:Qt5::QOffscreenIntegrationPlugin>" "${bundle_probe_list}")
        add_test(NAME platform.desktop_lifecycle COMMAND plugin_runtime_platform_bundle_probe --desktop-lifecycle ${bundle_probe_arguments})
        add_test(NAME platform.staged_bundles COMMAND plugin_runtime_platform_bundle_probe ${bundle_probe_arguments})
        set(PLUGIN_RUNTIME_TEST_LANGUAGE_PACK "" CACHE FILEPATH "Optional language package with a translated Start command")
        if(PLUGIN_RUNTIME_TEST_LANGUAGE_PACK)
            add_test(NAME platform.staged_language COMMAND plugin_runtime_platform_bundle_probe
                --language "${PLUGIN_RUNTIME_TEST_LANGUAGE_PACK}" ${bundle_probe_arguments})
            set_tests_properties(platform.staged_language PROPERTIES
                LABELS "platform;windows;integration;language" ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 105)
        endif()
        add_test(NAME platform.workspace_recovery COMMAND plugin_runtime_platform_bundle_probe --workspace-recovery ${bundle_probe_arguments})
        add_test(NAME platform.bundled_trial_startup COMMAND plugin_runtime_platform_bundle_probe --trial ${bundle_probe_arguments})
        add_test(NAME platform.bundled_confirmed_logs_recovery COMMAND plugin_runtime_platform_bundle_probe --confirmed-logs-recovery ${bundle_probe_arguments})
        set(PLUGIN_RUNTIME_TEST_BUNDLED_LOGS_UPDATE "" CACHE FILEPATH "Independently built, newer logs package for the staged update test")
        if(PLUGIN_RUNTIME_TEST_BUNDLED_LOGS_UPDATE)
            add_test(NAME platform.bundled_versioned_logs_trial COMMAND plugin_runtime_platform_bundle_probe
                --versioned-logs-trial "${PLUGIN_RUNTIME_TEST_BUNDLED_LOGS_UPDATE}" ${bundle_probe_arguments})
            set_tests_properties(platform.bundled_versioned_logs_trial PROPERTIES
                LABELS "platform;windows;integration;updater" ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 105)
        endif()
        add_test(NAME platform.staged_configuration_archive COMMAND plugin_runtime_platform_bundle_probe --configuration-archive ${bundle_probe_arguments})
        add_test(NAME platform.staged_historical_output COMMAND plugin_runtime_platform_bundle_probe --historical-output ${bundle_probe_arguments})
        add_test(NAME platform.staged_values_archive COMMAND plugin_runtime_platform_bundle_probe --publication-archive ${bundle_probe_arguments})
        add_test(NAME platform.staged_notification_archive COMMAND plugin_runtime_platform_bundle_probe --notification-archive ${bundle_probe_arguments})
        add_test(NAME platform.staged_notification_archive_fault COMMAND plugin_runtime_platform_bundle_probe --notification-archive-fault ${bundle_probe_arguments})
        set_tests_properties(platform.desktop_lifecycle platform.staged_bundles platform.workspace_recovery platform.bundled_trial_startup platform.bundled_confirmed_logs_recovery
            platform.staged_configuration_archive PROPERTIES
            LABELS "platform;windows;integration" ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 65)
        # 百轮共用一个子进程，外层另外预留暂存目录、启动和回收时间。
        set(desktop_lifecycle_seconds 180)
        target_compile_definitions(plugin_runtime_platform_bundle_probe PRIVATE
            PLUGIN_RUNTIME_DESKTOP_LIFECYCLE_SECONDS=${desktop_lifecycle_seconds})
        math(EXPR desktop_lifecycle_timeout "${desktop_lifecycle_seconds} + 20")
        set_tests_properties(platform.desktop_lifecycle PROPERTIES TIMEOUT ${desktop_lifecycle_timeout})
        set_tests_properties(platform.staged_historical_output platform.staged_values_archive
            platform.staged_notification_archive platform.staged_notification_archive_fault PROPERTIES
            LABELS "platform;windows;integration;logging" ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 105)
        add_test(NAME platform.bundled_update_state COMMAND plugin_runtime_platform_bundle_probe --overlay-state "${PLUGIN_RUNTIME_TEST_PLUGIN_ASSETS}")
        set_tests_properties(platform.bundled_update_state PROPERTIES LABELS "platform;windows;updater" TIMEOUT 40)
    endif()
endif()
plugin_runtime_target_defaults(plugin_runtime_workbench)
plugin_runtime_attach_icon(plugin_runtime_workbench)
