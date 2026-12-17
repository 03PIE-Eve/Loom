find_package(Threads REQUIRED)
set(plugin_runtime_core_type STATIC)
if(PLUGIN_RUNTIME_SHARED_CORE)
    set(plugin_runtime_core_type SHARED)
endif()
add_library(plugin_runtime_core ${plugin_runtime_core_type}
    replacement_borrow.cpp
    replacement_outputs.cpp
    replacement_inputs.cpp
    build_info.cpp
    fake_scheduler.cpp
    fake_clock.cpp
    scoped_timer.cpp
    effect.cpp
    instance.cpp
    state.cpp
    state_budget.cpp
    kernel.cpp
    lifecycle.cpp
    service.cpp
    service_notifications.cpp
    service_contract.cpp
    service_plan.cpp
    publication.cpp
    replacement.cpp
    replacement_scope.cpp
    replacement_stage.cpp
    replacement_state.cpp
    replacement_commit.cpp
    replacement_inspect.cpp
)
add_library(PluginRuntime::Core ALIAS plugin_runtime_core)
target_include_directories(plugin_runtime_core PUBLIC
    "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/sdk/include>"
)
target_compile_definitions(plugin_runtime_core PRIVATE PLUGIN_RUNTIME_SDK_VERSION="${PLUGIN_RUNTIME_SDK_VERSION}")
target_link_libraries(plugin_runtime_core PUBLIC Threads::Threads)
plugin_runtime_target_defaults(plugin_runtime_core)

if(PLUGIN_RUNTIME_SHARED_CORE)
    # All current SDK out-of-line APIs are functions, not imported global data.
    # This remains an exact-toolchain source SDK, not a stable public binary ABI.
    set_target_properties(plugin_runtime_core PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON DEBUG_POSTFIX d)
    target_compile_definitions(plugin_runtime_core PRIVATE PLUGIN_RUNTIME_CORE_SHARED=1)
endif()
