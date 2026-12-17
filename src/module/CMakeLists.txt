include("${PROJECT_SOURCE_DIR}/cmake/ModuleExceptionModel.cmake")
plugin_runtime_module_exception_model()
add_library(plugin_runtime_module STATIC ledger.cpp)
add_library(PluginRuntime::Module ALIAS plugin_runtime_module)
target_link_libraries(plugin_runtime_module PUBLIC PluginRuntime::Core)
plugin_runtime_target_defaults(plugin_runtime_module)

add_library(plugin_runtime_module_abi STATIC abi.cpp)
add_library(PluginRuntime::ModuleAbi ALIAS plugin_runtime_module_abi)
target_link_libraries(plugin_runtime_module_abi PUBLIC PluginRuntime::Module)
plugin_runtime_target_defaults(plugin_runtime_module_abi)

add_library(plugin_runtime_module_requests STATIC request.cpp json.cpp state_wire.cpp)
add_library(PluginRuntime::ModuleRequests ALIAS plugin_runtime_module_requests)
target_link_libraries(plugin_runtime_module_requests PUBLIC PluginRuntime::ModuleAbi)
plugin_runtime_target_defaults(plugin_runtime_module_requests)

if(WIN32 AND PLUGIN_RUNTIME_REQUIRE_QT5152)
    add_library(plugin_runtime_module_preflight STATIC manifest.cpp artifact.cpp)
    add_library(PluginRuntime::ModulePreflight ALIAS plugin_runtime_module_preflight)
    target_link_libraries(plugin_runtime_module_preflight PUBLIC PluginRuntime::Module PRIVATE Qt5::Core)
    target_compile_definitions(plugin_runtime_module_preflight PRIVATE QT_NO_KEYWORDS)
    plugin_runtime_target_defaults(plugin_runtime_module_preflight)

    add_library(plugin_runtime_module_install STATIC install.cpp install_directory.cpp)
    add_library(PluginRuntime::ModuleInstall ALIAS plugin_runtime_module_install)
    target_link_libraries(plugin_runtime_module_install PUBLIC PluginRuntime::ModulePreflight PRIVATE Qt5::Core)
    target_compile_definitions(plugin_runtime_module_install PRIVATE QT_NO_KEYWORDS)
    plugin_runtime_target_defaults(plugin_runtime_module_install)

    if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        include("${PROJECT_SOURCE_DIR}/cmake/QtPluginContract.cmake")
        plugin_runtime_qt_context_abi(context_abi)
        add_library(plugin_runtime_module_qt_preflight STATIC qt_manifest.cpp)
        add_library(PluginRuntime::ModuleQtPreflight ALIAS plugin_runtime_module_qt_preflight)
        target_link_libraries(plugin_runtime_module_qt_preflight PUBLIC PluginRuntime::ModulePreflight PRIVATE Qt5::Core)
        target_compile_definitions(plugin_runtime_module_qt_preflight PRIVATE QT_NO_KEYWORDS
            PLUGIN_RUNTIME_QT_CONTEXT_ABI=${context_abi}
            PLUGIN_RUNTIME_SDK_VERSION="${PLUGIN_RUNTIME_SDK_VERSION}" PLUGIN_RUNTIME_QT_COMPILER_VERSION="${CMAKE_CXX_COMPILER_VERSION}")
        plugin_runtime_target_defaults(plugin_runtime_module_qt_preflight)
    endif()

    add_library(plugin_runtime_module_native STATIC
        manager.cpp
        unload.cpp
        catalog.cpp
        catalog_registry.cpp
        reservation.cpp
        replacement_borrow.cpp
        replacement_sources.cpp
        replacement_commit.cpp
        runtime_origin.cpp
        instance_origin.cpp
    )
    add_library(PluginRuntime::ModuleNative ALIAS plugin_runtime_module_native)
    target_link_libraries(plugin_runtime_module_native PUBLIC PluginRuntime::ModulePreflight PRIVATE Qt5::Core)
    target_compile_definitions(plugin_runtime_module_native PRIVATE QT_NO_KEYWORDS)
    plugin_runtime_target_defaults(plugin_runtime_module_native)

    add_library(plugin_runtime_module_host STATIC host.cpp host_resources.cpp host_services.cpp runtime.cpp native_state.cpp)
    add_library(PluginRuntime::ModuleHost ALIAS plugin_runtime_module_host)
    target_link_libraries(plugin_runtime_module_host PUBLIC PluginRuntime::Module PRIVATE PluginRuntime::ModuleNative PluginRuntime::ModuleRequests Qt5::Core)
    target_compile_definitions(plugin_runtime_module_host PRIVATE QT_NO_KEYWORDS)
    plugin_runtime_target_defaults(plugin_runtime_module_host)
endif()

if(TARGET plugin_runtime_module_qt_preflight AND PLUGIN_RUNTIME_SHARED_CORE)
    add_library(plugin_runtime_qt_plugin_sdk INTERFACE)
    add_library(PluginRuntime::QtPluginSdk ALIAS plugin_runtime_qt_plugin_sdk)
    target_link_libraries(plugin_runtime_qt_plugin_sdk INTERFACE PluginRuntime::Core Qt5::Core)

    add_library(plugin_runtime_module_qt STATIC qt_module.cpp qt_runtime.cpp qt_state.cpp)
    add_library(PluginRuntime::ModuleQt ALIAS plugin_runtime_module_qt)
    target_link_libraries(plugin_runtime_module_qt PUBLIC PluginRuntime::ModuleNative PRIVATE PluginRuntime::ModuleQtPreflight PluginRuntime::ModuleRequests PluginRuntime::Qt Qt5::Core)
    target_compile_definitions(plugin_runtime_module_qt PRIVATE QT_NO_KEYWORDS)
    plugin_runtime_target_defaults(plugin_runtime_module_qt)
endif()
