<div align="center">

# ValStore

[![CI](https://github.com/grigoriykirillov/ValStore/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/grigoriykirillov/ValStore/actions/workflows/ci.yml)
![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C?style=flat-square&logo=cplusplus&logoColor=white)
![In-memory](https://img.shields.io/badge/storage-in--memory-087F73?style=flat-square)
![CMake](https://img.shields.io/badge/build-CMake-064F8C?style=flat-square&logo=cmake&logoColor=white)
![Google Test](https://img.shields.io/badge/tests-Google%20Test-5C4B8A?style=flat-square)
[![License: MIT](https://img.shields.io/badge/license-MIT-357A38?style=flat-square)](LICENSE)

</div>

ValStore is an in-memory key-value database for C++23 applications. Developers can use it to cache session data, queue jobs, and find nearby locations. It runs inside your application or as a TCP server. Data lasts only as long as the process.

## Quick start

This example keeps a shopping cart status in memory for one minute. In an empty directory, save the following as `main.cpp`.

```cpp
#include <iostream>

#include <valstore/valstore.hpp>

int main() {
    valstore::Database database;
    database.execute("SET cart:42 pending");
    database.execute("EXPIRE cart:42 60");

    const auto status = database.execute("GET cart:42");
    std::cout << valstore::formatter::Format(status) << '\n';
}
```

### CMake integration

Save this as `CMakeLists.txt` alongside `main.cpp`. CMake downloads ValStore and builds only the library.

```cmake
cmake_minimum_required(VERSION 3.24)
project(cart LANGUAGES CXX)

include(FetchContent)
FetchContent_Declare(
    valstore
    GIT_REPOSITORY https://github.com/grigoriykirillov/ValStore.git
    GIT_TAG main
)
FetchContent_MakeAvailable(valstore)

add_executable(cart main.cpp)
target_link_libraries(cart PRIVATE valstore::core)
```

### Run the example

On Ubuntu 26.04, use Git, CMake 3.24 or newer, Make, and GCC 15. Run these commands in the example directory. No browser is required.

```bash
CXX=g++-15 cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
./build/cart
```

**Expected output**

```text
"pending"
```

## Development build

To build ValStore itself, start in a separate directory. You also need Python 3.10+, Clang 22, LLVM 22, and clang-tidy 22.

```bash
git clone https://github.com/grigoriykirillov/ValStore.git
cd ValStore
export PATH="/usr/lib/llvm-22/bin:$PATH"
cmake --preset coverage
cmake --build --preset coverage --parallel 4
cmake --build --preset lint
./build/coverage/bin/valstore
```

The `coverage` preset builds ValStore in Debug mode with Clang and runs the unit and integration tests. Open `build/coverage/reports/combined/html/index.html` for combined coverage. The `lint` target runs clang-tidy. The last command opens the console. Type `EXIT` to close it.

## Benchmarks

From the repository root, build the C++ benchmarks in Release mode. CTest runs each Google Benchmark suite separately and saves the JSON reports under `build/benchmarks/reports/micro/`.

```bash
CXX=g++-15 cmake --preset benchmarks
cmake --build --preset benchmarks --parallel 4
ctest --preset benchmarks
```

## CLI stress test

Build the Release console from the repository root. The load generator sends 12 workloads at 10× scale through the executable and measures five runs after a warm-up.

```bash
CXX=g++-15 cmake --preset release
cmake --build --preset release --parallel 4
python3 benchmarks/cli/cli_bench.py --binary build/release/bin/valstore \
  --scale 10 --runs 5 --save build/stress.json
```
