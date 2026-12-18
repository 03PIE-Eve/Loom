cmake_minimum_required(VERSION 3.21)
project(StandaloneCoreConsumer LANGUAGES CXX)
find_package(PluginRuntime ${SDK_VERSION} EXACT CONFIG REQUIRED COMPONENTS Core NO_DEFAULT_PATH)
if(NOT TARGET PluginRuntime::Core OR TARGET PluginRuntime::Testing OR TARGET PluginRuntime::Qt OR
   TARGET PluginRuntime::Ui OR TARGET Qt5::Core OR TARGET WorkbenchHost::HostCatalog OR TARGET WorkbenchHost::HostWorkspace)
    message(FATAL_ERROR "The Core component must import only the Core SDK target.")
endif()
find_package(PluginRuntime ${SDK_VERSION} EXACT CONFIG REQUIRED COMPONENTS Testing NO_DEFAULT_PATH)
add_executable(core_consumer main.cpp)
target_link_libraries(core_consumer PRIVATE PluginRuntime::Testing)
target_compile_options(core_consumer PRIVATE /utf-8 /W4 /WX /permissive-)
add_custom_command(TARGET core_consumer POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:PluginRuntime::Core>" "$<TARGET_FILE_DIR:core_consumer>"
    VERBATIM)
