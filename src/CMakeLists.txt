add_library(
    valstore_core STATIC
    database/database.cpp
    database/commands/registry.cpp
    database/commands/common.cpp
    database/commands/string.cpp
    database/commands/list.cpp
    database/commands/set.cpp
    database/commands/geo/geo.cpp
    protocol/response/formatter.cpp
    protocol/request/lexer/lexer.cpp
    database/storage/memory/memory_tracker.cpp
    database/storage/values/geo/index/geo_index.cpp
    database/storage/values/geo/index/detail/quad_tree.cpp
)
add_library(valstore::core ALIAS valstore_core)
valstore_enable_warnings(valstore_core)

target_compile_features(valstore_core PUBLIC cxx_std_23)
if(VALSTORE_ENABLE_SIMD)
    target_compile_definitions(valstore_core PRIVATE VALSTORE_ENABLE_SIMD)
endif()

target_include_directories(valstore_core
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(valstore_core PUBLIC Threads::Threads)
