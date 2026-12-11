#include "sexafib60_reference.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <span>
#include <string_view>

using namespace paracine::num::sexafib60;

int main() {
    int errors = 0;
    const auto check = [&](bool condition, std::string_view msg) {
        if (!condition) { ++errors; std::cerr << "FAIL: " << msg << '\n'; }
    };

    struct Vector { std::uint64_t dec; std::string_view encoded; };
    constexpr std::array<Vector,8> vectors{{
        {0, "0"}, {59, "59"}, {60, "1:00"}, {150, "2:30"},
        {3600, "1:00:00"}, {5340, "1:29:00"}, {9045, "2:30:45"},
        {72000, "20:00:00"}
    }};
    for (const auto& v : vectors) {
        check(format60(v.dec) == v.encoded, "format vector");
        const auto parsed = parse60(v.encoded);
        check(parsed && *parsed == v.dec, "parse vector");
    }
    constexpr auto bad = std::array{
        "", "00", "01", "0:00", "1:0", "1:60", "60", "1::00",
        "2:30:", "+1", "-1", " 1", "1:000", "2:3", "1:3x"
    };
    for (auto source : bad) check(!parse60(source), "reject invalid or noncanonical input");

    constexpr auto example = scale60(150, 4);
    static_assert(example && *example == 72000);
    check(example && format60(*example) == "20:00:00", "golden scaling example");
    static_assert(scale_fib(150, 4) && *scale_fib(150, 4) == 1200);
    static_assert(scale60(1, 9) && *scale60(1, 9) == 5340);
    static_assert(fibonacci_u64(93) && *fibonacci_u64(93) == 12200160415121876738ULL);
    static_assert(!fibonacci_u64(94));
    static_assert(!scale60(1, 84));
    static_assert(!scale60(std::numeric_limits<std::uint64_t>::max(), 0));
    static_assert(scale60(0, 4) && *scale60(0, 4) == 0);
    static_assert(!scale60(0, 92));

    std::array<char, 2> small{};
    check(!format60_into(150, small) &&
        format60_into(150, small).error() == Error::buffer_too_small,
        "buffer-too-small is recoverable");

    // Reproducible broad round-trip sweep; no external random dependency.
    std::uint64_t state = 0x9e3779b97f4a7c15ULL;
    for (int i = 0; i < 10000; ++i) {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        const auto encoded_value = format60(state);
        const auto decoded_value = parse60(encoded_value);
        check(decoded_value && *decoded_value == state, "random round-trip");
    }

    const auto max = std::numeric_limits<std::uint64_t>::max();
    const auto encoded = format60(max);
    const auto decoded = parse60(encoded);
    check(decoded && *decoded == max, "uint64 maximum round-trip");
    check(!parse60(encoded + ":00"), "reject overlarge value");

    if (errors) { std::cerr << errors << " test(s) failed\n"; return 1; }
    std::cout << "PASS: SEXAFIB-60 C++23 reference tests\n";
    std::cout << "150 in base60 = " << format60(150) << '\n';
    std::cout << "scale60(150,4) = " << *example << " = " << format60(*example) << '\n';
    return 0;
}
