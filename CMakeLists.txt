cmake_minimum_required(VERSION 3.21)
project(angelscript-api-dumper VERSION 0.2.0 LANGUAGES CXX)

option(ANGELSCRIPT_API_DUMPER_BUILD_TESTS "Build and register the angelscript-api-dumper tests" ${PROJECT_IS_TOP_LEVEL})

add_library(angelscript-api-dumper INTERFACE)
add_library(angelscript-api-dumper::angelscript-api-dumper ALIAS angelscript-api-dumper)

target_include_directories(angelscript-api-dumper INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_features(angelscript-api-dumper INTERFACE cxx_std_20)

if(ANGELSCRIPT_API_DUMPER_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
