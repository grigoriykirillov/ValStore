<div align="center">

# ValStore

[![CI](https://github.com/grigoriykirillov/ValStore/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/grigoriykirillov/ValStore/actions/workflows/ci.yml)
[![Coverage](https://img.shields.io/endpoint?url=https%3A%2F%2Fraw.githubusercontent.com%2Fgrigoriykirillov%2FValStore%2Fbadges%2Fcoverage.json&style=flat-square)](https://github.com/grigoriykirillov/ValStore/actions/workflows/ci.yml?query=branch%3Amain)
[![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C?style=flat-square&logo=cplusplus&logoColor=white)](https://isocpp.org/std/the-Standard)
![CMake](https://img.shields.io/badge/build-CMake-064F8C?style=flat-square&logo=cmake&logoColor=white)
![Google Test](https://img.shields.io/badge/tests-Google%20Test-5C4B8A?style=flat-square)
[![License: MIT](https://img.shields.io/badge/license-MIT-357A38?style=flat-square)](LICENSE)

</div>

ValStore is a cross-platform, in-memory key-value database for C++23 applications on Linux, macOS, and Windows. Developers can use it to cache session data, queue jobs, and find nearby locations. It runs inside an application or as a TCP server. Data lasts only as long as the process.

## Quick start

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

### CMake Integration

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

## Documentation

| Guide | Topics |
|---|---|
| [Command reference](docs/commands.md) | Command syntax and examples for keys, strings, lists, sets, and geospatial queries |
| [Build and Test ValStore](docs/testing.md) | CMake presets, GoogleTest suites, sanitizers, and code coverage |
| [Benchmarks](benchmarks/README.md) | Google Benchmark, CLI workloads, TCP latency, and performance comparisons |

## License

Released under the [MIT License](LICENSE).
