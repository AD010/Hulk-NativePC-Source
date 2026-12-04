#pragma once
#include <cstdint>
#include <limits>

namespace hulk::eor::vm {
// Value-level semantics of original EInstance integer VM methods, verified in
// both x86 and USA PPC. No guest memory, VM frame layout or object offsets.
using IntegerBits = std::uint32_t;
static_assert(std::numeric_limits<IntegerBits>::digits == 32);
constexpr IntegerBits Add(IntegerBits a, IntegerBits b) noexcept { return a + b; }
constexpr IntegerBits Sub(IntegerBits a, IntegerBits b) noexcept { return a - b; }
constexpr IntegerBits Neg(IntegerBits a) noexcept { return IntegerBits{0} - a; }
constexpr IntegerBits Mul(IntegerBits a, IntegerBits b) noexcept { return a * b; }
// Flip the sign bit before unsigned comparison to preserve signed 32-bit order.
constexpr bool Less(IntegerBits a, IntegerBits b) noexcept {
    return (a ^ 0x80000000u) < (b ^ 0x80000000u);
}
constexpr bool Greater(IntegerBits a, IntegerBits b) noexcept { return Less(b, a); }
constexpr bool LessEqual(IntegerBits a, IntegerBits b) noexcept { return !Greater(a, b); }
constexpr bool GreaterEqual(IntegerBits a, IntegerBits b) noexcept { return !Less(a, b); }
constexpr bool Equal(IntegerBits a, IntegerBits b) noexcept { return a == b; }
constexpr bool NotEqual(IntegerBits a, IntegerBits b) noexcept { return !Equal(a, b); }
// Caller must handle the original VM error/trap path. No fabricated result is
// written on either exceptional input; neither C++ signed overflow nor /0.
enum class DivisionStatus : std::uint8_t { Ok, ZeroDivisor, SignedOverflow };
constexpr std::int64_t SignedValue(IntegerBits a) noexcept {
    return a < 0x80000000u ? static_cast<std::int64_t>(a)
                          : static_cast<std::int64_t>(a) - 0x100000000ll;
}
constexpr DivisionStatus DivMod(IntegerBits a, IntegerBits b,
                                IntegerBits& quotient, IntegerBits& remainder) noexcept {
    if (b == 0) return DivisionStatus::ZeroDivisor;
    if (a == 0x80000000u && b == 0xffffffffu) return DivisionStatus::SignedOverflow;
    const auto x = SignedValue(a), y = SignedValue(b);
    quotient = static_cast<IntegerBits>(x / y);
    remainder = static_cast<IntegerBits>(x % y);
    return DivisionStatus::Ok;
}
} // namespace hulk::eor::vm
