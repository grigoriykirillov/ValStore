#include <gtest/gtest.h>

#include <string>

#include "database/storage/values/string_type.hpp"

namespace {

using valstore::storage::types::StringType;

TEST(StringType, AppendTracksLengthAndMemoryIncludingEmbeddedNulls) {
    std::string source = "abc";
    StringType value{source};
    source.clear();
    EXPECT_FALSE(value.empty());
    const auto before = GetBytes(value);

    value.append(std::string(200, '\0'));
    EXPECT_EQ(value.length(), 203u);
    EXPECT_EQ(value.data, "abc" + std::string(200, '\0'));
    EXPECT_GT(GetBytes(value), before);
}

} // namespace
