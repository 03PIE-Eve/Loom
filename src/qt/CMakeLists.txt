# A same-toolchain plugin must call the same scheduler implementation as its host:
# a static copy would register a different private Qt wake event type in each DLL.
set(plugin_runtime_qt_type STATIC)
if(PLUGIN_RUNTIME_SHARED_CORE)
    set(plugin_runtime_qt_type SHARED)
endif()
add_library(plugin_runtime_qt ${plugin_runtime_qt_type} scheduler.cpp object.cpp clock.cpp connection.cpp worker.cpp)
add_library(PluginRuntime::Qt ALIAS plugin_runtime_qt)
target_link_libraries(plugin_runtime_qt PUBLIC PluginRuntime::Core Qt5::Core)
target_compile_definitions(plugin_runtime_qt PUBLIC QT_NO_KEYWORDS)
plugin_runtime_target_defaults(plugin_runtime_qt)
if(PLUGIN_RUNTIME_SHARED_CORE)
    set_target_properties(plugin_runtime_qt PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON DEBUG_POSTFIX d)
endif()
