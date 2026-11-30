#include "lunar/core/time.hpp"

#include <limits>

#if defined(_MSC_VER) && defined(_M_X64) && !defined(__SIZEOF_INT128__)
#include <intrin.h>
#endif

namespace lunar {
namespace {

static_assert(kTicksPerSecond > 0, "the tick rate must be positive");

/// Minimal unsigned 128-bit value, used only for exact intermediate math.
struct Wide {
    std::uint64_t high{0};
    std::uint64_t low{0};
};

#if defined(__SIZEOF_INT128__) && !defined(LUNAR_CORE_FORCE_PORTABLE_INT_MATH)

__extension__ typedef unsigned __int128 WideUInt;

[[nodiscard]] Wide multiply_wide(std::uint64_t left, std::uint64_t right) noexcept {
    const WideUInt product = static_cast<WideUInt>(left) * static_cast<WideUInt>(right);
    return Wide{
        static_cast<std::uint64_t>(product >> 64),
        static_cast<std::uint64_t>(product),
    };
}

/// Precondition: value.high < divisor, so the quotient fits in 64 bits.
[[nodiscard]] std::uint64_t divide_wide(
    Wide value,
    std::uint64_t divisor,
    std::uint64_t& remainder) noexcept {
    const WideUInt dividend =
        (static_cast<WideUInt>(value.high) << 64) | static_cast<WideUInt>(value.low);
    remainder = static_cast<std::uint64_t>(dividend % static_cast<WideUInt>(divisor));
    return static_cast<std::uint64_t>(dividend / static_cast<WideUInt>(divisor));
}

#elif defined(_MSC_VER) && defined(_M_X64) && !defined(LUNAR_CORE_FORCE_PORTABLE_INT_MATH)

[[nodiscard]] Wide multiply_wide(std::uint64_t left, std::uint64_t right) noexcept {
    unsigned __int64 high = 0;
    const unsigned __int64 low = _umul128(left, right, &high);
    return Wide{static_cast<std::uint64_t>(high), static_cast<std::uint64_t>(low)};
}

/// Precondition: value.high < divisor, so the quotient fits in 64 bits.
[[nodiscard]] std::uint64_t divide_wide(
    Wide value,
    std::uint64_t divisor,
    std::uint64_t& remainder) noexcept {
    unsigned __int64 rest = 0;
    const unsigned __int64 quotient = _udiv128(value.high, value.low, divisor, &rest);
    remainder = static_cast<std::uint64_t>(rest);
    return static_cast<std::uint64_t>(quotient);
}

#else

// Portable fallback for compilers without a 128-bit integer type or the MSVC
// x64 intrinsics. Correct but intentionally simple: it only runs on platforms
// outside the shipping targets.
[[nodiscard]] Wide multiply_wide(std::uint64_t left, std::uint64_t right) noexcept {
    const std::uint64_t left_low = left & 0xFFFF'FFFFu;
    const std::uint64_t left_high = left >> 32;
    const std::uint64_t right_low = right & 0xFFFF'FFFFu;
    const std::uint64_t right_high = right >> 32;

    const std::uint64_t lowest = left_low * right_low;
    const std::uint64_t middle = (left_high * right_low) + (lowest >> 32);
    const std::uint64_t cross = (middle & 0xFFFF'FFFFu) + (left_low * right_high);

    Wide product;
    product.low = (cross << 32) | (lowest & 0xFFFF'FFFFu);
    product.high = (left_high * right_high) + (middle >> 32) + (cross >> 32);
    return product;
}

/// Precondition: value.high < divisor, so the quotient fits in 64 bits.
[[nodiscard]] std::uint64_t divide_wide(
    Wide value,
    std::uint64_t divisor,
    std::uint64_t& remainder) noexcept {
    std::uint64_t quotient = 0;
    std::uint64_t rest = value.high;
    for (int bit = 63; bit >= 0; --bit) {
        const std::uint64_t carry = rest >> 63;
        rest = (rest << 1) | ((value.low >> static_cast<unsigned>(bit)) & 1u);
        quotient <<= 1;
        if (carry != 0 || rest >= divisor) {
            rest -= divisor;
            quotient |= 1u;
        }
    }
    remainder = rest;
    return quotient;
}

#endif

struct DivisionResult {
    std::uint64_t magnitude{0};
    bool overflow{false};
};

/// Computes round_half_away_from_zero(magnitude * multiplier / divisor) on
/// unsigned magnitudes. Precondition: divisor != 0.
[[nodiscard]] DivisionResult divide_rounded(
    std::uint64_t magnitude,
    std::uint64_t multiplier,
    std::uint64_t divisor) noexcept {
    const Wide product = multiply_wide(magnitude, multiplier);
    if (product.high >= divisor) {
        return DivisionResult{0, true};
    }

    std::uint64_t remainder = 0;
    std::uint64_t quotient = divide_wide(product, divisor, remainder);

    // remainder < divisor, so divisor - remainder cannot underflow.
    if (remainder != 0 && remainder >= divisor - remainder) {
        if (quotient == std::numeric_limits<std::uint64_t>::max()) {
            return DivisionResult{0, true};
        }
        ++quotient;
    }
    return DivisionResult{quotient, false};
}

[[nodiscard]] std::uint64_t magnitude_of(std::int64_t value) noexcept {
    // Two's complement negation expressed on the unsigned type: defined for
    // INT64_MIN and for every other value.
    return value < 0
        ? (~static_cast<std::uint64_t>(value) + 1u)
        : static_cast<std::uint64_t>(value);
}

/// Signed wrapper around divide_rounded. nullopt means the exact result does
/// not fit in int64_t.
[[nodiscard]] std::optional<std::int64_t> rounded_signed(
    std::uint64_t magnitude,
    bool negative,
    std::uint64_t multiplier,
    std::uint64_t divisor) noexcept {
    const DivisionResult result = divide_rounded(magnitude, multiplier, divisor);
    if (result.overflow) {
        return std::nullopt;
    }

    constexpr std::uint64_t kMaxPositive =
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    constexpr std::uint64_t kMaxNegativeMagnitude = kMaxPositive + 1u;
    const std::uint64_t limit = negative ? kMaxNegativeMagnitude : kMaxPositive;
    if (result.magnitude > limit) {
        return std::nullopt;
    }

    if (!negative) {
        return static_cast<std::int64_t>(result.magnitude);
    }
    if (result.magnitude == kMaxNegativeMagnitude) {
        return std::numeric_limits<std::int64_t>::min();
    }
    return -static_cast<std::int64_t>(result.magnitude);
}

[[nodiscard]] std::uint64_t ticks_per_frame_multiplier(RationalFps fps) noexcept {
    // At most 254,016,000 * (2^32 - 1) < 2^63, so this cannot overflow.
    return static_cast<std::uint64_t>(kTicksPerSecond) * static_cast<std::uint64_t>(fps.denominator);
}

} // namespace

std::optional<TimeTicks> try_ticks_from_frame(std::int64_t frame, RationalFps fps) noexcept {
    if (!fps.is_valid()) {
        return std::nullopt;
    }
    return rounded_signed(
        magnitude_of(frame),
        frame < 0,
        ticks_per_frame_multiplier(fps),
        static_cast<std::uint64_t>(fps.numerator));
}

TimeTicks ticks_from_frame(std::int64_t frame, RationalFps fps) noexcept {
    const std::optional<TimeTicks> exact = try_ticks_from_frame(frame, fps);
    if (exact.has_value()) {
        return *exact;
    }
    if (!fps.is_valid()) {
        return 0;
    }
    return frame < 0
        ? std::numeric_limits<TimeTicks>::min()
        : std::numeric_limits<TimeTicks>::max();
}

std::optional<std::int64_t> try_frame_from_ticks(TimeTicks ticks, RationalFps fps) noexcept {
    if (!fps.is_valid()) {
        return std::nullopt;
    }
    return rounded_signed(
        magnitude_of(ticks),
        ticks < 0,
        static_cast<std::uint64_t>(fps.numerator),
        ticks_per_frame_multiplier(fps));
}

std::int64_t frame_from_ticks(TimeTicks ticks, RationalFps fps) noexcept {
    const std::optional<std::int64_t> exact = try_frame_from_ticks(ticks, fps);
    if (exact.has_value()) {
        return *exact;
    }
    if (!fps.is_valid()) {
        return 0;
    }
    return ticks < 0
        ? std::numeric_limits<std::int64_t>::min()
        : std::numeric_limits<std::int64_t>::max();
}

double seconds_from_ticks(TimeTicks ticks) noexcept {
    return static_cast<double>(ticks) / static_cast<double>(kTicksPerSecond);
}

} // namespace lunar
