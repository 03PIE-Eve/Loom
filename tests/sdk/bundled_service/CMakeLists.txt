cmake_minimum_required(VERSION 3.21)
project(ServiceConsumer VERSION 1.0.0 LANGUAGES CXX)

find_package(WorkbenchHost CONFIG REQUIRED)
include("${WorkbenchHost_CMAKE_DIR}/BundledService.cmake")
plugin_runtime_add_bundled_service(service_fixture org.example.service example.service activateFixture service)
target_sources(service_fixture PRIVATE service.cpp)
