#include <gtest/gtest.h>
#include "valstore/memory_unit.hpp"

namespace {

using valstore::storage::MemoryUnit;
using valstore::storage::operator""_b;
using valstore::storage::operator""_gb;
using valstore::storage::operator""_kb;
using valstore::storage::operator""_mb;

TEST(MemoryUnit, BinaryUnitsScaleByPowersOfTwo) {
    EXPECT_EQ(static_cast<size_t>(100_b), 100u);
    EXPECT_EQ(1024_b, 1_kb);
    EXPECT_EQ(1024_kb, 1_mb);
    EXPECT_EQ(valstore::storage::ParseMemoryUnit("1MB"), 1_mb);
    EXPECT_EQ(1024_mb, 1_gb);
    EXPECT_EQ((1_gb).bytes(), 1024ULL * 1024ULL * 1024ULL);
}

TEST(MemoryUnit, ArithmeticClampsNegativeResultsToZero) {
    MemoryUnit memory;
    EXPECT_EQ(memory, 0_b);
    memory += 1_kb;
    EXPECT_EQ(memory, 512_b + 512_b);
    EXPECT_EQ(memory - 512_b, 512_b);

    EXPECT_EQ(memory - 2_kb, 0_b);
    memory -= 2_kb;
    EXPECT_EQ(memory, 0_b);
}

TEST(MemoryUnit, ComparisonOrdering) {
    EXPECT_LT(1_kb, 1_mb);
    EXPECT_GT(1_gb, 1_mb);
    EXPECT_LE(1_kb, 1_kb);
    EXPECT_GE(1_mb, 1_kb);
}

} // namespace
