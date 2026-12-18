include_guard(GLOBAL)
function(_plugin_runtime_qt_plugin_compile_options target)
    target_compile_features(${target} PRIVATE cxx_std_17)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    set_target_properties(${target} PROPERTIES MSVC_RUNTIME_LIBRARY "${PluginRuntime_SDK_RUNTIME}")
endfunction()

# IQtInstanceV1::activate 按值传递 Context。记录捕获修订后布局改变，旧版本没有标记。
function(plugin_runtime_qt_context_abi output)
    set(${output} 2 PARENT_SCOPE)
endfunction()

# 插件、随附服务和预检夹具使用同一份工具链声明。
function(plugin_runtime_qt_toolchain_json output)
    plugin_runtime_qt_context_abi(context_abi)
    set(${output} "{\"sdkVersion\":\"${PLUGIN_RUNTIME_SDK_VERSION}\",\"contextAbi\":${context_abi},\"qtVersion\":\"5.15.2\",\"compiler\":\"MSVC\",\"compilerVersion\":\"${CMAKE_CXX_COMPILER_VERSION}\",\"runtime\":\"$<IF:$<CONFIG:Debug>,MDd,MD>\",\"pointerBits\":64,\"cppStandard\":201703,\"iteratorDebug\":$<IF:$<CONFIG:Debug>,2,0>,\"debug\":$<IF:$<CONFIG:Debug>,true,false>}" PARENT_SCOPE)
endfunction()
