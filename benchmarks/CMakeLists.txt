find_package(benchmark CONFIG QUIET)
if(NOT TARGET benchmark::benchmark)
    include(FetchContent)

    FetchContent_Declare(
        benchmark
        GIT_REPOSITORY https://github.com/google/benchmark.git
        GIT_TAG        v1.8.3
    )
    set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_WERROR OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(benchmark)

    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|AppleClang")
        foreach(tgt benchmark benchmark_main)
            if(TARGET ${tgt})
                get_target_property(_opts ${tgt} COMPILE_OPTIONS)
                if(_opts)
                    list(REMOVE_ITEM _opts -Werror)
                    set_target_properties(${tgt} PROPERTIES COMPILE_OPTIONS "${_opts}")
                endif()
                target_compile_options(${tgt} PRIVATE -Wno-c2y-extensions)
            endif()
        endforeach()
    endif()
endif()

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
