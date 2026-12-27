cmake_minimum_required(VERSION 3.24)

function(report name binary)
    set(directory "${REPORTS}/${name}")
    file(MAKE_DIRECTORY "${directory}")
    execute_process(
        COMMAND "${PROFDATA}" merge -sparse ${ARGN} -o "${directory}/tests.profdata"
        COMMAND_ERROR_IS_FATAL ANY
    )

    set(options "${binary}" "-instr-profile=${directory}/tests.profdata" -sources src include apps)
    execute_process(
        COMMAND "${COV}" report ${options}
        OUTPUT_FILE "${directory}/coverage.txt"
        COMMAND_ERROR_IS_FATAL ANY
    )
    execute_process(
        COMMAND "${COV}" export -summary-only ${options}
        OUTPUT_FILE "${directory}/coverage.json"
        COMMAND_ERROR_IS_FATAL ANY
    )
    execute_process(
        COMMAND "${COV}" show -format=html "-output-dir=${directory}/html" ${options}
        COMMAND_ERROR_IS_FATAL ANY
    )
endfunction()

file(MAKE_DIRECTORY "${REPORTS}")
foreach(suite IN ITEMS unit integration)
    string(TOUPPER "${suite}" target)
    set(profile "${REPORTS}/${suite}.profraw")
    set(ENV{LLVM_PROFILE_FILE} "${profile}")
    execute_process(
        COMMAND "${${target}}" "--gtest_output=xml:${REPORTS}/${suite}.xml"
        COMMAND_ERROR_IS_FATAL ANY
    )
    report("${suite}" "${${target}}" "${profile}")
    list(APPEND profiles "${profile}")
endforeach()

set(ENV{LLVM_PROFILE_FILE} "${REPORTS}/cli.profraw")
execute_process(COMMAND "${CLI}" --help OUTPUT_QUIET COMMAND_ERROR_IS_FATAL ANY)
report(combined "${MAP}" ${profiles} "${REPORTS}/cli.profraw")
file(READ "${REPORTS}/combined/coverage.txt" summary)
message("${summary}")
