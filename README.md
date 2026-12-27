<div align="center">

# ValStore

[![CI](https://github.com/grigoriykirillov/ValStore/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/grigoriykirillov/ValStore/actions/workflows/ci.yml)
[![Coverage](https://img.shields.io/endpoint?url=https%3A%2F%2Fraw.githubusercontent.com%2Fgrigoriykirillov%2FValStore%2Fbadges%2Fcoverage.json&style=flat-square)](https://github.com/grigoriykirillov/ValStore/actions/workflows/ci.yml?query=branch%3Amain)
[![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C?style=flat-square&logo=cplusplus&logoColor=white)](https://isocpp.org/std/the-Standard)
![CMake](https://img.shields.io/badge/build-CMake-064F8C?style=flat-square&logo=cmake&logoColor=white)
![Google Test](https://img.shields.io/badge/tests-Google%20Test-5C4B8A?style=flat-square)
[![License: MIT](https://img.shields.io/badge/license-MIT-357A38?style=flat-square)](LICENSE)

</div>

ValStore is an in-memory key-value database for C++23. Embed it in an application or run it as a TCP server to share data between clients. Use it to cache sessions, queue jobs, or find nearby locations. Data lasts until the process exits.

## Quick start

This example stores a shopping cart’s status, sets a one-minute expiration, and reads the value back.

On Ubuntu 26.04, use Git, CMake 3.24 or newer, Make, and GCC 15. No browser is required.

### Create the application

Save the following as `main.cpp` in an empty directory.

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

### Link ValStore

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

Run these commands in the example directory.

```bash
CXX=g++-15 cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
./build/cart
```

The application prints the stored value.

```text
"pending"
```

## Build and test ValStore

Start in a separate directory with Python 3.10+, Clang 22, LLVM 22, and clang-tidy 22 installed. The following commands build ValStore in Debug mode, run the tests and static analysis, and open the console.

```bash
git clone https://github.com/grigoriykirillov/ValStore.git
cd ValStore
export PATH="/usr/lib/llvm-22/bin:$PATH"
cmake --preset coverage
cmake --build --preset coverage --parallel 4
cmake --build --preset lint
./build/coverage/bin/valstore
```

Type `EXIT` to close the console. Open `build/coverage/reports/combined/html/index.html` to inspect test coverage.

## Benchmarks

Run both workloads from the repository root.

### Google Benchmark

CTest runs each suite separately and saves the JSON reports in `build/benchmarks/reports/micro/`.

```bash
CXX=g++-15 cmake --preset benchmarks
cmake --build --preset benchmarks --parallel 4
ctest --preset benchmarks
```

### CLI stress test

The load generator sends 12 workloads at 10× scale through the executable and measures five runs after a warm-up.

```bash
CXX=g++-15 cmake --preset release
cmake --build --preset release --parallel 4
python3 benchmarks/cli/cli_bench.py --binary build/release/bin/valstore \
  --scale 10 --runs 5 --save build/stress.json
```

## License

Released under the [MIT License](LICENSE).
