#pragma once

#include <gtest/gtest.h>

#include <string>
#include <string_view>

#include "valstore/valstore.hpp"

namespace valstore::tests {

class DatabaseTest : public testing::Test {
protected:
    valstore::Database database;

    std::string run(std::string_view line) {
        return valstore::formatter::Format(database.execute(line));
    }
};

} // namespace valstore::tests
