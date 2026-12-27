#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."
build=build/checks
reports="$build/reports"

cmake -S . -B "$build" -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug \
    -DVALSTORE_BUILD_TESTS=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    -DCMAKE_CXX_FLAGS="${CXXFLAGS:-} -fprofile-instr-generate -fcoverage-mapping"
cmake --build "$build" --parallel 4

for suite in unit integration; do
    binary="$build/tests/valstore_${suite}_tests"
    report="$reports/$suite"
    mkdir -p "$report"

    LLVM_PROFILE_FILE="$report/tests.profraw" "$binary" --gtest_output="xml:$report/tests.xml"
    llvm-profdata merge -sparse "$report/tests.profraw" -o "$report/tests.profdata"

    options=("$binary" -instr-profile="$report/tests.profdata" -sources src include apps)
    llvm-cov report "${options[@]}" | tee "$report/coverage.txt"
    llvm-cov export -summary-only "${options[@]}" > "$report/coverage.json"
    llvm-cov show -format=html -output-dir="$report/html" "${options[@]}"
done

run-clang-tidy -p "$build" -j 4 -warnings-as-errors='*' \
    -checks='-*,bugprone-use-after-move,bugprone-dangling-handle' \
    '^(?!.*[/]build/checks/_deps/).*/(apps|src)/.*\.cpp$'
