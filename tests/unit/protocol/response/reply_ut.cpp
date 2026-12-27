#include <gtest/gtest.h>

#include <limits>
#include <string>
#include <variant>

#include "valstore/formatter.hpp"
#include "valstore/reply.hpp"

namespace {

using valstore::Reply;

struct FormatCase {
    const char* name;
    Reply reply;
    std::string expected;
};

class ReplyFormatTest : public testing::TestWithParam<FormatCase> {};

TEST_P(ReplyFormatTest, PreservesConsoleRepresentation) {
    EXPECT_EQ(valstore::formatter::Format(GetParam().reply), GetParam().expected);
}

INSTANTIATE_TEST_SUITE_P(Alternatives, ReplyFormatTest, testing::Values(
    FormatCase{"Minimum", Reply::Integer{std::numeric_limits<int64_t>::min()}, "(integer) -9223372036854775808"},
    FormatCase{"Array", Reply::Array{"a", "b"}, "1) \"a\"\n2) \"b\""},
    FormatCase{"Double", Reply::Double{2.71828}, "2.718"}
), [](const auto& test) { return test.param.name; });

TEST(ReplyFieldTest, TypedAccessDoesNotCopyThePayload) {
    const Reply reply = Reply::String{"example"};

    ASSERT_TRUE(reply.is<Reply::String>());
    EXPECT_FALSE(reply.is<Reply::Error>());
    EXPECT_EQ(reply.get_if<Reply::Error>(), nullptr);

    const auto* string = reply.get_if<Reply::String>();
    ASSERT_NE(string, nullptr);
    EXPECT_EQ(string, &std::get<Reply::String>(reply.value()));
    EXPECT_EQ(string->value, "example");
}

} // namespace
