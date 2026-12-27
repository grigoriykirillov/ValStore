cmake_minimum_required(VERSION 3.20)

project(valstore VERSION 1.0 LANGUAGES CXX)

if(APPLE)
    set(CMAKE_AR /usr/bin/ar)
    set(CMAKE_RANLIB /usr/bin/ranlib)
endif()

option(VALSTORE_ENABLE_SIMD "Enable lexer SIMD on supported targets" ON)
option(BUILD_CLI "Build console and TCP server" ON)
option(BUILD_TESTS "Build GoogleTest tests" OFF)
option(BUILD_BENCHMARKS "Build Google Benchmark targets" OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Threads REQUIRED)
add_subdirectory(src)

if(BUILD_CLI OR BUILD_TESTS OR (BUILD_BENCHMARKS AND UNIX))
    add_subdirectory(apps)
endif()

if(BUILD_TESTS OR BUILD_BENCHMARKS)
    enable_testing()
endif()

if(BUILD_TESTS)
    add_subdirectory(tests)
endif()

if(BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()
