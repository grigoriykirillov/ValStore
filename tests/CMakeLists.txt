include(FetchContent)
include(GoogleTest)

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/releases/download/v1.16.0/googletest-1.16.0.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    FIND_PACKAGE_ARGS 1.16 CONFIG NAMES GTest
)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_library(
    valstore_unit_objects OBJECT
    unit/database/commands/registry_ut.cpp
    unit/protocol/response/reply_ut.cpp
    unit/containers/hash_map/hashmap_ut.cpp
    unit/database/storage/memory/memory_tracker_ut.cpp
    unit/database/storage/memory/memory_unit_ut.cpp
    unit/protocol/request/lexer/lexer_ut.cpp
    unit/protocol/request/parser/parser_ut.cpp
    unit/protocol/request/lexer/token_ut.cpp
    unit/database/storage/storage_ut.cpp
    unit/database/storage/values/geo/coordinates/coordinates_ut.cpp
    unit/database/storage/values/geo/index/geo_index_ut.cpp
    unit/database/storage/values/list_type_ut.cpp
    unit/database/storage/values/set_type_ut.cpp
    unit/database/storage/values/string_type_ut.cpp
    unit/database/storage/expiration/ttl_manager_ut.cpp
)
target_include_directories(valstore_unit_objects PRIVATE ${PROJECT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(valstore_unit_objects PUBLIC valstore::core GTest::gmock)

add_executable(valstore_unit_tests)
target_link_libraries(valstore_unit_tests PRIVATE valstore_unit_objects GTest::gmock_main)
gtest_discover_tests(valstore_unit_tests NO_PRETTY_TYPES NO_PRETTY_VALUES)

add_library(
    valstore_integration_objects OBJECT
    integration/cli_ut.cpp
    integration/commands_ut.cpp
    integration/database_ut.cpp
    integration/geo_ut.cpp
    integration/lists_ut.cpp
    integration/sets_ut.cpp
    integration/session_ut.cpp
)
target_link_libraries(valstore_integration_objects PUBLIC valstore_app GTest::gtest)

add_executable(valstore_integration_tests)
target_link_libraries(valstore_integration_tests PRIVATE valstore_integration_objects GTest::gtest_main)
gtest_discover_tests(valstore_integration_tests NO_PRETTY_VALUES)

if(VALSTORE_TEST_TCP)
    if(NOT TARGET valstore)
        message(FATAL_ERROR "VALSTORE_TEST_TCP requires VALSTORE_BUILD_CLI")
    endif()

    find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
    add_test(
        NAME server.tcp
        COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/integration/tcp.py" $<TARGET_FILE:valstore>
    )
    set_tests_properties(server.tcp PROPERTIES TIMEOUT 20)
endif()
