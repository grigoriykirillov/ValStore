#pragma once

namespace valstore::parser {

enum class ParseError {
    TooFewArguments,
    TooManyArguments,
    WrongType,
    OutOfRange
};

} // namespace valstore::parser
