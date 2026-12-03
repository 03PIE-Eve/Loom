include_guard(GLOBAL)
function(_plugin_runtime_qt_plugin_compile_options target)
    target_compile_features(${target} PRIVATE cxx_std_17)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    set_target_properties(${target} PROPERTIES MSVC_RUNTIME_LIBRARY "${PluginRuntime_SDK_RUNTIME}")
endfunction()

# One exact-toolchain contract for production plugins and their negative fixtures.
function(plugin_runtime_qt_toolchain_json output)
    set(${output} "{\"sdkVersion\":\"${PLUGIN_RUNTIME_SDK_VERSION}\",\"qtVersion\":\"5.15.2\",\"compiler\":\"MSVC\",\"compilerVersion\":\"${CMAKE_CXX_COMPILER_VERSION}\",\"runtime\":\"$<IF:$<CONFIG:Debug>,MDd,MD>\",\"pointerBits\":64,\"cppStandard\":201703,\"iteratorDebug\":$<IF:$<CONFIG:Debug>,2,0>,\"debug\":$<IF:$<CONFIG:Debug>,true,false>}" PARENT_SCOPE)
endfunction()
