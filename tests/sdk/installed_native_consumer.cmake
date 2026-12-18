# C 夹具只使用搬迁后的 SDK。每个子进程退出后才能删除其驻留 DLL。
cmake_minimum_required(VERSION 3.21)
file(REAL_PATH "${HOST_BUILD}" host)
string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef suffix)
set(scratch "${host}/native-sdk-${suffix}")
if(EXISTS "${scratch}")
    message(FATAL_ERROR "SDK consumer test directory already exists: ${scratch}")
endif()
include("${STAGE_SDK_SCRIPT}")
stage_consumer_sdk("${scratch}/original")
file(RENAME "${scratch}/original" "${scratch}/relocated")
file(COPY "${CMAKE_CURRENT_LIST_DIR}/native" DESTINATION "${scratch}")
file(COPY "${CMAKE_CURRENT_LIST_DIR}/../fixtures/business_fixture.c"
          "${CMAKE_CURRENT_LIST_DIR}/../fixtures/module_fixture.c" DESTINATION "${scratch}/native")
execute_process(COMMAND "${CMAKE_COMMAND}" -S "${scratch}/native" -B "${scratch}/build"
    -G "${HOST_GENERATOR}" "-DCMAKE_MAKE_PROGRAM=${HOST_MAKE_PROGRAM}"
    "-DCMAKE_C_COMPILER=${HOST_C_COMPILER}" "-DCMAKE_BUILD_TYPE=${HOST_CONFIG}"
    "-DSDK_INCLUDE=${scratch}/relocated/${SDK_INCLUDE_DIR}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_COMMAND}" --build "${scratch}/build" --verbose COMMAND_ERROR_IS_FATAL ANY)
foreach(kind IN ITEMS base prefix major short_table required digest)
    set(image "${kind}")
    if(kind STREQUAL "digest")
        set(image base)
    endif()
    execute_process(COMMAND "${TEST_EXE}" "${kind}" "${scratch}/${kind}" "${scratch}/build/${image}.dll"
        WORKING_DIRECTORY "${scratch}" COMMAND_ERROR_IS_FATAL ANY)
endforeach()
file(REAL_PATH "${scratch}" actual_scratch)
if(NOT actual_scratch STREQUAL scratch)
    message(FATAL_ERROR "SDK consumer test directory moved: ${scratch}")
endif()
file(REMOVE_RECURSE "${scratch}")
