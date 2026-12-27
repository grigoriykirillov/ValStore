include(FetchContent)

FetchContent_Declare(
    benchmark
    URL https://github.com/google/benchmark/archive/refs/tags/v1.10.0.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    FIND_PACKAGE_ARGS 1.10 CONFIG
)

set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_WERROR OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(benchmark)

function(add_microbenchmark group)
    add_executable(${group}_bench ${ARGN})
    target_link_libraries(${group}_bench PRIVATE valstore::core benchmark::benchmark_main)
    target_include_directories(${group}_bench PRIVATE ${PROJECT_SOURCE_DIR}/src)
endfunction()

add_microbenchmark(storage micro/storage/keys.cpp micro/storage/collections.cpp)
add_microbenchmark(ttl micro/storage/ttl.cpp)
add_microbenchmark(set micro/commands/sets.cpp)
add_microbenchmark(list micro/commands/lists.cpp)
add_microbenchmark(growth micro/commands/growth.cpp)
add_microbenchmark(geo micro/storage/geo.cpp)
add_microbenchmark(parser micro/protocol/parser.cpp)
add_microbenchmark(lookup micro/protocol/lookup.cpp)
add_microbenchmark(hashmap micro/containers/hashmap.cpp)

target_include_directories(ttl_bench PRIVATE ${PROJECT_SOURCE_DIR}/tests/unit/support)

find_package(Python3 3.9 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME benchmarks.check
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.py"
            --check --bin-dir "$<TARGET_FILE_DIR:storage_bench>")
endif()

if(UNIX)
    add_executable(session_bench server/session_bench.cpp)
    target_link_libraries(session_bench PRIVATE valstore_app)
endif()
