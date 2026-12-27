cmake_minimum_required(VERSION 3.24)
project(valstore_consumer LANGUAGES CXX)

include(FetchContent)
FetchContent_Declare(
    valstore
    GIT_REPOSITORY https://github.com/grigoriykirillov/ValStore.git
    GIT_TAG main
)
FetchContent_MakeAvailable(valstore)

if(TARGET valstore OR TARGET valstore_unit_tests OR TARGET storage_bench)
    message(FATAL_ERROR "ValStore enabled standalone targets in the consumer")
endif()

add_executable(cart main.cpp)
target_link_libraries(cart PRIVATE valstore::core)

enable_testing()
add_test(NAME cart COMMAND cart)
set_tests_properties(cart PROPERTIES PASS_REGULAR_EXPRESSION "pending")
