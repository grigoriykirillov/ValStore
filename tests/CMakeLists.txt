find_package(GTest QUIET)
if(NOT TARGET GTest::gmock_main)
    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/releases/download/v1.16.0/googletest-1.16.0.tar.gz
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()

include(GoogleTest)

add_executable(valstore_unit_tests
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
target_include_directories(valstore_unit_tests PRIVATE ${PROJECT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(valstore_unit_tests PRIVATE valstore::core GTest::gmock_main)
gtest_discover_tests(valstore_unit_tests NO_PRETTY_TYPES NO_PRETTY_VALUES)

add_executable(valstore_integration_tests
    integration/cli_ut.cpp
    integration/commands_ut.cpp
    integration/database_ut.cpp
    integration/geo_ut.cpp
    integration/lists_ut.cpp
    integration/sets_ut.cpp
    integration/session_ut.cpp
)
target_link_libraries(valstore_integration_tests PRIVATE valstore_app GTest::gtest_main)
gtest_discover_tests(valstore_integration_tests NO_PRETTY_VALUES)
