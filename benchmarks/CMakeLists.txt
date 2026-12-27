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

set(report_directory "${PROJECT_BINARY_DIR}/reports/micro")
file(MAKE_DIRECTORY "${report_directory}")

function(add_microbenchmark group)
    add_executable(${group}_bench ${ARGN})
    valstore_enable_warnings(${group}_bench)
    target_link_libraries(${group}_bench PRIVATE valstore::core benchmark::benchmark_main)
    target_include_directories(${group}_bench PRIVATE ${PROJECT_SOURCE_DIR}/src)

    add_test(
        NAME benchmark.${group}
        COMMAND ${group}_bench
            --benchmark_min_time=0.02s
            --benchmark_repetitions=5
            --benchmark_out_format=json
            "--benchmark_out=${report_directory}/${group}.json"
    )
    set_tests_properties(benchmark.${group} PROPERTIES LABELS benchmark RUN_SERIAL TRUE)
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

if(UNIX)
    add_executable(session_bench server/session_bench.cpp)
    valstore_enable_warnings(session_bench)
    target_link_libraries(session_bench PRIVATE valstore_app)
endif()
