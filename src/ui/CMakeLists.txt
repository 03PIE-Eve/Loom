if(PLUGIN_RUNTIME_SHARED_CORE)
    # The shared business SDK exports the facades; the official plugin owns the windows.
    add_library(plugin_runtime_ui SHARED)
    set_target_properties(plugin_runtime_ui PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON DEBUG_POSTFIX d)
    # CMake's MSVC .def generator uses object timestamps when the exported source list shrinks.
    set_property(SOURCE contributions.cpp APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_LIST_FILE}")
else()
    add_library(plugin_runtime_ui STATIC)
endif()
add_library(PluginRuntime::Ui ALIAS plugin_runtime_ui)
target_sources(plugin_runtime_ui PRIVATE contributions.cpp)
target_link_libraries(plugin_runtime_ui PUBLIC PluginRuntime::Qt Qt5::Widgets)
plugin_runtime_target_defaults(plugin_runtime_ui)

if(TARGET plugin_runtime_qt_plugin_sdk)
    # Plugins receive the UI/Qt SDK, never the host's module directory or configuration driver.
    add_library(plugin_runtime_qt_ui_plugin_sdk INTERFACE)
    add_library(PluginRuntime::QtUiPluginSdk ALIAS plugin_runtime_qt_ui_plugin_sdk)
    target_link_libraries(plugin_runtime_qt_ui_plugin_sdk INTERFACE PluginRuntime::QtPluginSdk PluginRuntime::Ui)
    add_library(plugin_runtime_desktop_sdk INTERFACE)
    add_library(PluginRuntime::DesktopSdk ALIAS plugin_runtime_desktop_sdk)
    target_link_libraries(plugin_runtime_desktop_sdk INTERFACE PluginRuntime::QtUiPluginSdk)
endif()
