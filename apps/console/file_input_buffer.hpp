#pragma once

#include <array>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace valstore::cli::detail {

class FileInputBuffer final {
public:
    explicit FileInputBuffer(std::FILE* file) : file_(file) {}

    FileInputBuffer(const FileInputBuffer&) = delete;
    FileInputBuffer& operator=(const FileInputBuffer&) = delete;

    [[nodiscard]] static bool supports(std::FILE* file) noexcept {
#ifdef _WIN32
        (void)file;
        return false;
#else
        struct stat input{};
        return fstat(fileno(file), &input) == 0 && S_ISREG(input.st_mode);
#endif
    }

    [[nodiscard]] std::optional<std::string_view> next_line() {
        partial_line_.clear();

        while (true) {
            if (remaining_.empty()) {
                const auto count = std::fread(buffer_.data(), 1, buffer_.size(), file_);
                if (count == 0) {
                    if (partial_line_.empty()) return std::nullopt;
                    return partial_line_;
                }

                remaining_ = {buffer_.data(), count};
            }

            const auto newline = remaining_.find('\n');
            if (newline == std::string_view::npos) {
                partial_line_.append(remaining_);
                remaining_ = {};
                continue;
            }

            const auto line = remaining_.substr(0, newline);
            remaining_.remove_prefix(newline + 1);
            if (partial_line_.empty()) return line;

            partial_line_.append(line);
            return partial_line_;
        }
    }

private:
    static constexpr size_t kBufferSize = 64 * 1024;

    std::FILE* file_;
    std::array<char, kBufferSize> buffer_;
    std::string_view remaining_;
    std::string partial_line_;
};

} // namespace valstore::cli::detail
