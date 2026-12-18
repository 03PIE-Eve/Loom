# 单独搬迁安装树，用独立 CMake 工程构建并运行无 Qt 的真实插件测试。
cmake_minimum_required(VERSION 3.21)
file(REAL_PATH "${HOST_BUILD}" host)
string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef suffix)
set(scratch "${host}/core-consumer-${suffix}")
if(EXISTS "${scratch}")
    message(FATAL_ERROR "SDK consumer test directory already exists: ${scratch}")
endif()
include("${STAGE_SDK_SCRIPT}")
stage_consumer_sdk("${scratch}/original")
file(RENAME "${scratch}/original" "${scratch}/relocated")
if(NOT EXISTS "${scratch}/relocated/${SDK_CMAKE_DIR}/PluginRuntimeConfig.cmake")
    message(FATAL_ERROR "The relocated SDK is missing its CMake package.")
endif()
file(COPY "${CMAKE_CURRENT_LIST_DIR}/fixture" DESTINATION "${scratch}")
# 同时检查进程和 Core DLL 的实际导入表，保留原始清单供 CI 归档。
function(check_imports image)
    execute_process(COMMAND "${HOST_LINKER}" /dump /nologo /dependents "${image}"
        OUTPUT_VARIABLE imports COMMAND_ERROR_IS_FATAL ANY)
    message(STATUS "${image}\n${imports}")
    string(TOLOWER "${imports}" imports)
    if(NOT imports MATCHES "[.]dll" OR imports MATCHES "qt[0-9]+[a-z0-9_]*[.]dll")
        message(FATAL_ERROR "Missing dependency list or unexpected Qt import in ${image}")
    endif()
endfunction()

# 分别配置两个外部工程，避免上一次 find_package 结果掩盖模板缺失的依赖。
function(run_consumer source name)
    set(build "${scratch}/${name}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -S "${source}" -B "${build}"
        -G "${HOST_GENERATOR}" "-DCMAKE_MAKE_PROGRAM=${HOST_MAKE_PROGRAM}"
        "-DCMAKE_CXX_COMPILER=${HOST_CXX_COMPILER}" "-DCMAKE_BUILD_TYPE=${HOST_CONFIG}"
        "-DPluginRuntime_DIR=${scratch}/relocated/${SDK_CMAKE_DIR}"
        "-DSDK_VERSION=${HOST_SDK_VERSION}" -DCMAKE_DISABLE_FIND_PACKAGE_Qt5=ON
        COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${CMAKE_COMMAND}" --build "${build}" COMMAND_ERROR_IS_FATAL ANY)
    check_imports("${build}/${CORE_DLL}")
    foreach(program IN ITEMS ${name} ${ARGN})
        check_imports("${build}/${program}.exe")
        execute_process(COMMAND "${build}/${program}.exe" WORKING_DIRECTORY "${build}" COMMAND_ERROR_IS_FATAL ANY)
    endforeach()
endfunction()
run_consumer("${scratch}/fixture" core_consumer)
run_consumer("${scratch}/relocated/${SDK_SHARE_DIR}/examples/runtime" composition_demo trace_config_demo readiness_demo call_policy_demo)
file(REAL_PATH "${scratch}" actual_scratch)
if(NOT actual_scratch STREQUAL scratch)
    message(FATAL_ERROR "SDK consumer test directory moved: ${scratch}")
endif()
file(REMOVE_RECURSE "${scratch}")
