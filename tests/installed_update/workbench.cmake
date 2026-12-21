# 通过 CMake 的项目钩子接入测试，由插件仓库提供业务验证，不向发行目标引入依赖。
include_guard(GLOBAL)
function(update_add_probe)
    add_executable(update_probe EXCLUDE_FROM_ALL
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/probe.cpp"
        "${PROJECT_SOURCE_DIR}/app/plugin_workbench/brand.cpp")
    target_link_libraries(update_probe PRIVATE plugin_runtime_external_workbench)
    target_include_directories(update_probe PRIVATE "$ENV{LOOM_SCENARIO}" "$ENV{LOOM_TEST_CONTRACTS}/include")
    target_compile_definitions(update_probe PRIVATE PLUGIN_RUNTIME_PRODUCT_VERSION="${PROJECT_VERSION}")
    plugin_runtime_target_defaults(update_probe)
endfunction()
cmake_language(DEFER CALL update_add_probe)
