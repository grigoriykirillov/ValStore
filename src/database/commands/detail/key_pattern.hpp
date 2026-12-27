#pragma once

#include <cstddef>
#include <string_view>
#include <utility>

namespace valstore::commands::detail {

class KeyPattern {
public:
    explicit KeyPattern(std::string_view pattern) : pattern_(pattern) {
        const auto first = pattern.find_first_of("*?");
        if (first == std::string_view::npos) {
            kind_ = Kind::Literal;
        } else if (first == pattern.size() - 1 && pattern.back() == '*') {
            kind_ = Kind::Prefix;
            pattern_.remove_suffix(1);
        } else if (pattern.front() == '*' && pattern.find_last_of("*?") == 0) {
            kind_ = Kind::Suffix;
            pattern_.remove_prefix(1);
        }
    }

    bool is_literal() const noexcept { return kind_ == Kind::Literal; }

    bool operator()(std::string_view key) const noexcept {
        switch (kind_) {
            case Kind::Literal: return key == pattern_;
            case Kind::Prefix: return key.starts_with(pattern_);
            case Kind::Suffix: return key.ends_with(pattern_);
            case Kind::Wildcard: return matches_wildcard(key);
        }

        std::unreachable();
    }

private:
    enum class Kind { Literal, Prefix, Suffix, Wildcard };

    std::string_view pattern_;
    Kind kind_ = Kind::Wildcard;

    bool matches_wildcard(std::string_view key) const noexcept {
        size_t pattern_index = 0;
        size_t key_index = 0;
        size_t after_star = std::string_view::npos;
        size_t star_end = 0;

        while (key_index < key.size()) {
            if (pattern_index < pattern_.size() && pattern_[pattern_index] == '*') {
                after_star = ++pattern_index;
                star_end = key_index;
            } else if (pattern_index < pattern_.size() &&
                       (pattern_[pattern_index] == '?' || pattern_[pattern_index] == key[key_index])) {
                ++pattern_index;
                ++key_index;
            } else if (after_star != std::string_view::npos) {
                pattern_index = after_star;
                key_index = ++star_end;
            } else {
                return false;
            }
        }

        return pattern_.find_first_not_of('*', pattern_index) == std::string_view::npos;
    }
};

} // namespace valstore::commands::detail
