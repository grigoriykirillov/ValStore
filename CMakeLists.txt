cmake_minimum_required(VERSION 3.24)

project(
    valstore
    VERSION 1.0.0
    LANGUAGES CXX
)

option(VALSTORE_ENABLE_SIMD "Enable lexer SIMD on supported targets" ON)
option(VALSTORE_BUILD_CLI "Build the console and TCP server" ${PROJECT_IS_TOP_LEVEL})
option(VALSTORE_BUILD_TESTS "Build GoogleTest suites" OFF)
option(VALSTORE_TEST_TCP "Test loopback TCP connections when building tests" OFF)
option(VALSTORE_BUILD_BENCHMARKS "Build Google Benchmark workloads" OFF)

option(VALSTORE_ENABLE_COVERAGE "Generate LLVM coverage reports" OFF)
set(VALSTORE_SANITIZERS "" CACHE STRING "Sanitizers for ValStore targets")

if(VALSTORE_TEST_TCP AND NOT (VALSTORE_BUILD_TESTS AND VALSTORE_BUILD_CLI))
    message(FATAL_ERROR "VALSTORE_TEST_TCP requires VALSTORE_BUILD_TESTS=ON and VALSTORE_BUILD_CLI=ON")
endif()

if(VALSTORE_ENABLE_COVERAGE)
    if(NOT VALSTORE_BUILD_TESTS OR NOT VALSTORE_BUILD_CLI)
        message(FATAL_ERROR "VALSTORE_ENABLE_COVERAGE requires VALSTORE_BUILD_TESTS=ON and VALSTORE_BUILD_CLI=ON")
    endif()
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR MSVC)
        message(FATAL_ERROR "Coverage requires Clang and matching LLVM tools")
    endif()
endif()

if(NOT VALSTORE_SANITIZERS STREQUAL "")
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU" OR MSVC)
        message(FATAL_ERROR "ValStore sanitizers require Clang or GCC")
    endif()
    if(NOT VALSTORE_SANITIZERS MATCHES "^(address|undefined|thread)(,(address|undefined|thread))*$")
        message(FATAL_ERROR "VALSTORE_SANITIZERS expects a comma-separated list of address, undefined, thread")
    endif()
    if(VALSTORE_SANITIZERS MATCHES "address" AND VALSTORE_SANITIZERS MATCHES "thread")
        message(FATAL_ERROR "AddressSanitizer and ThreadSanitizer require separate builds")
    endif()
endif()

function(valstore_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE AND CMAKE_AR MATCHES "/binutils/|/gnu-binutils/")
    set(CMAKE_AR /usr/bin/ar)
    set(CMAKE_RANLIB /usr/bin/ranlib)
endif()

find_package(Threads REQUIRED)
add_subdirectory(src)

if(VALSTORE_SANITIZERS)
    target_compile_options(valstore_core PUBLIC -fsanitize=${VALSTORE_SANITIZERS} -fno-omit-frame-pointer)
    target_link_options(valstore_core PUBLIC -fsanitize=${VALSTORE_SANITIZERS})
endif()

if(VALSTORE_BUILD_CLI OR VALSTORE_BUILD_TESTS OR (VALSTORE_BUILD_BENCHMARKS AND UNIX))
    add_subdirectory(apps)
endif()

if(VALSTORE_BUILD_TESTS OR VALSTORE_BUILD_BENCHMARKS)
    enable_testing()
endif()

if(VALSTORE_BUILD_TESTS)
    add_subdirectory(tests)
endif()

if(VALSTORE_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()

if(VALSTORE_ENABLE_COVERAGE)
    include(cmake/Coverage.cmake)
endif()
