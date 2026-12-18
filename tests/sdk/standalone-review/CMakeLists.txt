# 通过独立工程精确导入已发布的 Core 和 Testing，并将配套 Core DLL 复制到程序旁。
cmake_minimum_required(VERSION 3.21)
project(OutsideConsumer LANGUAGES CXX)

find_package(PluginRuntime 1.0.0 EXACT CONFIG REQUIRED COMPONENTS Core Testing NO_DEFAULT_PATH)
add_executable(dependency dependency.cpp)
target_link_libraries(dependency PRIVATE PluginRuntime::Testing)
target_compile_options(dependency PRIVATE /utf-8 /W4 /WX /permissive-)
add_custom_command(TARGET dependency POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:PluginRuntime::Core>" "$<TARGET_FILE_DIR:dependency>"
    VERBATIM)
