#ifndef PARACINE_2027_SEXAFIB60_REFERENCE_HPP
#define PARACINE_2027_SEXAFIB60_REFERENCE_HPP

// Paracine 2027 SEXAFIB-60: portable C++23 reference subset.
// Scope: canonical nonnegative uint64_t base-60 formatting/parsing and
// checked unsigned-64-bit Fibonacci scaling. This is NOT a Paracine compiler.

#include <array>
#include <cstdint>
#include <expected>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace paracine::num::sexafib60 {

enum class Error {
    empty,
    invalid_syntax,
    noncanonical,
    digit_out_of_range,
    numeric_overflow,
    level_out_of_range,
    buffer_too_small
};

template<class T>
using Checked = std::expected<T, Error>;

[[nodiscard]] constexpr Checked<std::uint64_t> checked_add(
    std::uint64_t a, std::uint64_t b) noexcept {
    constexpr auto max = std::numeric_limits<std::uint64_t>::max();
    if (b > max - a) return std::unexpected(Error::numeric_overflow);
    return a + b;
}

[[nodiscard]] constexpr Checked<std::uint64_t> checked_mul(
    std::uint64_t a, std::uint64_t b) noexcept {
    constexpr auto max = std::numeric_limits<std::uint64_t>::max();
    if (a != 0 && b > max / a) return std::unexpected(Error::numeric_overflow);
    return a * b;
}

// Strict canonical ASCII: '0', '59', '2:30', '1:00:00'.
[[nodiscard]] constexpr Checked<std::uint64_t> parse60(
    std::string_view source) noexcept {
    if (source.empty()) return std::unexpected(Error::empty);
    std::uint64_t value = 0;
    std::size_t begin = 0;
    bool first = true;
    while (begin < source.size()) {
        const auto sep = source.find(':', begin);
        const auto end = (sep == std::string_view::npos) ? source.size() : sep;
        const auto size = end - begin;
        if (size == 0 || size > 2) return std::unexpected(Error::invalid_syntax);
        if (!first && size != 2) return std::unexpected(Error::noncanonical);
        if (first && size == 2 && source[begin] == '0')
            return std::unexpected(Error::noncanonical);
        std::uint32_t digit = 0;
        for (auto i = begin; i != end; ++i) {
            if (source[i] < '0' || source[i] > '9')
                return std::unexpected(Error::invalid_syntax);
            digit = digit * 10U + static_cast<std::uint32_t>(source[i] - '0');
        }
        if (digit >= 60U) return std::unexpected(Error::digit_out_of_range);
        if (first && sep != std::string_view::npos && digit == 0U)
            return std::unexpected(Error::noncanonical);
        const auto mul = checked_mul(value, 60);
        if (!mul) return std::unexpected(mul.error());
        const auto add = checked_add(*mul, digit);
        if (!add) return std::unexpected(add.error());
        value = *add;
        first = false;
        if (sep == std::string_view::npos) return value;
        begin = sep + 1;
        if (begin == source.size()) return std::unexpected(Error::invalid_syntax);
    }
    return value;
}

// No-allocation, locale-independent canonical ASCII writer.
[[nodiscard]] constexpr Checked<std::size_t> format60_into(
    std::uint64_t value, std::span<char> output) noexcept {
    std::array<char, 48> reversed{};
    std::size_t size = 0;
    do {
        const auto digit = static_cast<unsigned>(value % 60);
        value /= 60;
        reversed[size++] = static_cast<char>('0' + digit % 10);
        if (value > 0 || digit >= 10)
            reversed[size++] = static_cast<char>('0' + digit / 10);
        if (value > 0) reversed[size++] = ':';
    } while (value > 0);
    if (size > output.size()) return std::unexpected(Error::buffer_too_small);
    for (std::size_t i = 0; i != size; ++i) output[i] = reversed[size - 1 - i];
    return size;
}

// Convenience allocating wrapper. Production Paracine offers a separate
// explicitly fallible string-producing function with an `alloc` effect.
[[nodiscard]] inline std::string format60(std::uint64_t value) {
    std::array<char, 48> buffer{};
    const auto size = format60_into(value, buffer);
    return std::string(buffer.data(), *size);
}

// F_0 = 0, F_1 = 1. Largest Fibonacci number fitting uint64_t is F_93.
[[nodiscard]] constexpr Checked<std::uint64_t> fibonacci_u64(
    std::uint32_t index) noexcept {
    if (index > 93) return std::unexpected(Error::level_out_of_range);
    if (index == 0) return 0;
    std::uint64_t a = 0, b = 1;
    for (std::uint32_t i = 2; i <= index; ++i) {
        const auto next = checked_add(a, b);
        if (!next) return std::unexpected(next.error());
        a = b;
        b = *next;
    }
    return b;
}

[[nodiscard]] constexpr Checked<std::uint64_t> fib_coefficient(
    std::uint32_t level) noexcept {
    if (level > 91) return std::unexpected(Error::level_out_of_range);
    return fibonacci_u64(level + 2);
}

[[nodiscard]] constexpr Checked<std::uint64_t> scale_fib(
    std::uint64_t value, std::uint32_t level) noexcept {
    const auto coefficient = fib_coefficient(level);
    if (!coefficient) return std::unexpected(coefficient.error());
    return checked_mul(value, *coefficient);
}

[[nodiscard]] constexpr Checked<std::uint64_t> scale60(
    std::uint64_t value, std::uint32_t level) noexcept {
    const auto coefficient = fib_coefficient(level);
    if (!coefficient) return std::unexpected(coefficient.error());
    const auto factor = checked_mul(60, *coefficient);
    if (!factor) return std::unexpected(factor.error());
    return checked_mul(value, *factor);
}

}  // namespace paracine::num::sexafib60

#endif
