#include <iostream>

#include <valstore/valstore.hpp>

int main() {
    valstore::Database database;
    database.execute("SET cart:42 pending");
    database.execute("EXPIRE cart:42 60");

    const auto status = database.execute("GET cart:42");
    std::cout << valstore::formatter::Format(status) << '\n';
}
