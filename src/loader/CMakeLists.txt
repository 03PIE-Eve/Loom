add_library(plugin_runtime_loader STATIC configuration.cpp)
add_library(PluginRuntime::Loader ALIAS plugin_runtime_loader)
target_include_directories(plugin_runtime_loader PUBLIC "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/sdk/include>")
plugin_runtime_target_defaults(plugin_runtime_loader)

add_subdirectory("${PROJECT_SOURCE_DIR}/third_party/libyaml" "${CMAKE_BINARY_DIR}/third_party/libyaml")
add_library(plugin_runtime_config_yaml STATIC yaml.cpp validation.cpp)
add_library(PluginRuntime::ConfigYaml ALIAS plugin_runtime_config_yaml)
target_link_libraries(plugin_runtime_config_yaml PUBLIC PluginRuntime::Loader PRIVATE plugin_runtime_libyaml)
plugin_runtime_target_defaults(plugin_runtime_config_yaml)

add_library(plugin_runtime_config_coordinator STATIC coordinator.cpp)
add_library(PluginRuntime::ConfigCoordinator ALIAS plugin_runtime_config_coordinator)
target_link_libraries(plugin_runtime_config_coordinator PUBLIC PluginRuntime::ConfigYaml PluginRuntime::Core)
plugin_runtime_target_defaults(plugin_runtime_config_coordinator)

add_library(plugin_runtime_config_definitions STATIC definitions.cpp)
add_library(PluginRuntime::ConfigDefinitions ALIAS plugin_runtime_config_definitions)
target_link_libraries(plugin_runtime_config_definitions PUBLIC PluginRuntime::ConfigYaml PluginRuntime::Core)
plugin_runtime_target_defaults(plugin_runtime_config_definitions)
target_link_libraries(plugin_runtime_config_coordinator PUBLIC PluginRuntime::ConfigDefinitions)

add_library(plugin_runtime_config_kernel STATIC kernel_driver.cpp replacement_claim.cpp)
add_library(PluginRuntime::ConfigKernel ALIAS plugin_runtime_config_kernel)
target_link_libraries(plugin_runtime_config_kernel PUBLIC PluginRuntime::ConfigCoordinator PluginRuntime::ConfigDefinitions)
plugin_runtime_target_defaults(plugin_runtime_config_kernel)

add_library(plugin_runtime_config_store STATIC store.cpp)
add_library(PluginRuntime::ConfigStore ALIAS plugin_runtime_config_store)
target_link_libraries(plugin_runtime_config_store PUBLIC PluginRuntime::ConfigYaml PluginRuntime::Core)
plugin_runtime_target_defaults(plugin_runtime_config_store)

add_library(plugin_runtime_config_session STATIC session.cpp target_commit.cpp)
add_library(PluginRuntime::ConfigSession ALIAS plugin_runtime_config_session)
target_link_libraries(plugin_runtime_config_session PUBLIC PluginRuntime::ConfigCoordinator PluginRuntime::ConfigStore PluginRuntime::ConfigDefinitions)
plugin_runtime_target_defaults(plugin_runtime_config_session)

add_library(plugin_runtime_config_replacement STATIC
    configuration_commit.cpp
    configuration_reconstruction.cpp
)
add_library(PluginRuntime::ConfigReplacement ALIAS plugin_runtime_config_replacement)
target_link_libraries(plugin_runtime_config_replacement PUBLIC PluginRuntime::ConfigSession PluginRuntime::ConfigKernel)
plugin_runtime_target_defaults(plugin_runtime_config_replacement)

if(PLUGIN_RUNTIME_REQUIRE_QT5152)
    add_library(plugin_runtime_config_file_qt STATIC qt_file.cpp)
    add_library(PluginRuntime::ConfigFileQt ALIAS plugin_runtime_config_file_qt)
    target_link_libraries(plugin_runtime_config_file_qt PUBLIC PluginRuntime::ConfigYaml Qt5::Core)
    target_compile_definitions(plugin_runtime_config_file_qt PUBLIC QT_NO_KEYWORDS)
    plugin_runtime_target_defaults(plugin_runtime_config_file_qt)

    add_library(plugin_runtime_config_io_qt STATIC qt_io.cpp qt_watcher.cpp)
    add_library(PluginRuntime::ConfigIoQt ALIAS plugin_runtime_config_io_qt)
    target_link_libraries(plugin_runtime_config_io_qt PUBLIC PluginRuntime::ConfigStore PluginRuntime::ConfigFileQt PluginRuntime::Qt)
    plugin_runtime_target_defaults(plugin_runtime_config_io_qt)

    add_library(plugin_runtime_config_store_qt STATIC qt_store.cpp)
    add_library(PluginRuntime::ConfigStoreQt ALIAS plugin_runtime_config_store_qt)
    target_link_libraries(plugin_runtime_config_store_qt PUBLIC PluginRuntime::ConfigStore PluginRuntime::ConfigFileQt)
    plugin_runtime_target_defaults(plugin_runtime_config_store_qt)
endif()
