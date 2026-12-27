#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <string_view>

#if defined(VALSTORE_ENABLE_SIMD) && VALSTORE_ENABLE_SIMD
#if defined(__AARCH64EL__) && defined(__ARM_NEON) && __has_include(<arm_neon.h>)
#include <arm_neon.h>
#define VALSTORE_LEXER_NEON
#elif __has_include(<emmintrin.h>) && !defined(_M_ARM64EC) && \
    ((defined(__x86_64__) && defined(__SSE2__)) || defined(_M_X64))
#include <emmintrin.h>
#define VALSTORE_LEXER_SSE2
#endif
#endif

namespace valstore::parser::detail {

constexpr bool IsSpace(char character) noexcept {
    return character == ' ' || (character >= '\t' && character <= '\r');
}

enum class TokenBoundary { Space, QuoteOrEscape };

template <TokenBoundary boundary>
constexpr bool IsBoundary(char character) noexcept {
    if constexpr (boundary == TokenBoundary::Space) return IsSpace(character);
    return character == '"' || character == '\\';
}

#if defined(VALSTORE_LEXER_NEON)
template <TokenBoundary boundary>
inline size_t FirstBoundary(const char* data) noexcept {
    const auto bytes = vld1q_u8(reinterpret_cast<const uint8_t*>(data));
    uint8x16_t matches;
    if constexpr (boundary == TokenBoundary::Space) {
        const auto controls = vsubq_u8(bytes, vdupq_n_u8('\t'));
        matches = vorrq_u8(vceqq_u8(bytes, vdupq_n_u8(' ')), vcleq_u8(controls, vdupq_n_u8('\r' - '\t')));
    } else {
        matches = vorrq_u8(vceqq_u8(bytes, vdupq_n_u8('"')), vceqq_u8(bytes, vdupq_n_u8('\\')));
    }

    constexpr int kBitsPerByte = 4;
    const auto packed = vshrn_n_u16(vreinterpretq_u16_u8(matches), kBitsPerByte);
    const auto mask = vget_lane_u64(vreinterpret_u64_u8(packed), 0);
    return std::countr_zero(mask) / kBitsPerByte;
}
#elif defined(VALSTORE_LEXER_SSE2)
template <TokenBoundary boundary>
inline size_t FirstBoundary(const char* data) noexcept {
    const auto bytes = _mm_loadu_si128(reinterpret_cast<const __m128i*>(data));
    __m128i matches;
    if constexpr (boundary == TokenBoundary::Space) {
        const auto controls = _mm_sub_epi8(bytes, _mm_set1_epi8('\t'));
        const auto excess = _mm_subs_epu8(controls, _mm_set1_epi8('\r' - '\t'));
        const auto spaces = _mm_cmpeq_epi8(bytes, _mm_set1_epi8(' '));
        matches = _mm_or_si128(spaces, _mm_cmpeq_epi8(excess, _mm_setzero_si128()));
    } else {
        const auto quotes = _mm_cmpeq_epi8(bytes, _mm_set1_epi8('"'));
        matches = _mm_or_si128(quotes, _mm_cmpeq_epi8(bytes, _mm_set1_epi8('\\')));
    }

    return std::countr_zero(static_cast<uint16_t>(_mm_movemask_epi8(matches)));
}
#endif

template <TokenBoundary boundary>
inline size_t FindBoundary(std::string_view input, size_t position) noexcept {
#if defined(VALSTORE_LEXER_NEON) || defined(VALSTORE_LEXER_SSE2)
    constexpr size_t kBlockSize = 16;
    while (input.size() - position >= kBlockSize) {
        const size_t offset = FirstBoundary<boundary>(input.data() + position);
        if (offset < kBlockSize) return position + offset;
        position += kBlockSize;
    }
#endif

    while (position < input.size() && !IsBoundary<boundary>(input[position])) ++position;
    return position;
}

} // namespace valstore::parser::detail

#undef VALSTORE_LEXER_NEON
#undef VALSTORE_LEXER_SSE2
