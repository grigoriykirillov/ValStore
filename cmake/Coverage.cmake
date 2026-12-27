if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR MSVC)
    message(FATAL_ERROR "Coverage requires Clang and matching LLVM tools")
endif()
if(NOT VALSTORE_BUILD_TESTS OR NOT VALSTORE_BUILD_CLI)
    message(FATAL_ERROR "Coverage requires the tests and CLI")
endif()

get_filename_component(llvm_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
find_program(llvm_profdata llvm-profdata HINTS "${llvm_bin}" REQUIRED)
find_program(llvm_cov llvm-cov HINTS "${llvm_bin}" REQUIRED)

target_compile_options(valstore_core PUBLIC -fprofile-instr-generate -fcoverage-mapping)
target_link_options(valstore_core PUBLIC -fprofile-instr-generate)

add_executable(valstore_coverage_map EXCLUDE_FROM_ALL apps/main.cpp)
target_link_libraries(valstore_coverage_map PRIVATE valstore_unit_objects valstore_integration_objects)

add_custom_target(coverage
    COMMAND "${CMAKE_COMMAND}"
        "-DUNIT=$<TARGET_FILE:valstore_unit_tests>"
        "-DINTEGRATION=$<TARGET_FILE:valstore_integration_tests>"
        "-DCLI=$<TARGET_FILE:valstore>"
        "-DMAP=$<TARGET_FILE:valstore_coverage_map>"
        "-DPROFDATA=${llvm_profdata}"
        "-DCOV=${llvm_cov}"
        "-DREPORTS=${PROJECT_BINARY_DIR}/reports"
        -P "${CMAKE_CURRENT_LIST_DIR}/ReportCoverage.cmake"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    USES_TERMINAL
    VERBATIM
)

add_custom_target(lint
    COMMAND run-clang-tidy -p "${PROJECT_BINARY_DIR}" -j 4 "-warnings-as-errors=*"
        "-checks=-*,bugprone-use-after-move,bugprone-dangling-handle"
        "^(?!.*[/]_deps/).*/(apps|src)/.*[.]cpp$"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    USES_TERMINAL
    VERBATIM
)
