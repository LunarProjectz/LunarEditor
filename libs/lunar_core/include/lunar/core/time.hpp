#pragma once

#include <cstdint>
#include <optional>

namespace lunar {

/// Exact timeline position, measured in ticks at kTicksPerSecond.
using TimeTicks = std::int64_t;

/// 254,016,000 ticks/second divides evenly by 24, 25, 30, 48, 50, 60, 120, 240,
/// 44,100, and 48,000. NTSC rates remain exact rationals; 29.97 and 59.94
/// require rounded tick boundaries because their ticks/frame are not integral.
constexpr TimeTicks kTicksPerSecond = 254'016'000;

/// Frame rate stored as an exact reduced rational. A zero denominator is
/// normalized to {0, 1}, which is the canonical invalid frame rate.
struct RationalFps {
    std::uint32_t numerator{24};
    std::uint32_t denominator{1};

    constexpr RationalFps() noexcept = default;

    constexpr RationalFps(std::uint32_t numerator_value, std::uint32_t denominator_value) noexcept {
        if (denominator_value == 0) {
            numerator = 0;
            denominator = 1;
            return;
        }
        const std::uint32_t divisor = greatest_common_divisor(numerator_value, denominator_value);
        numerator = numerator_value / divisor;
        denominator = denominator_value / divisor;
    }

    [[nodiscard]] constexpr bool is_valid() const noexcept {
        return numerator != 0 && denominator != 0;
    }

    /// True for rates of the form fps * 1000 / 1001 (23.976, 29.97, 59.94, ...).
    [[nodiscard]] constexpr bool is_ntsc() const noexcept {
        return is_valid() && denominator == 1001;
    }

    [[nodiscard]] constexpr double value() const noexcept {
        return is_valid()
            ? static_cast<double>(numerator) / static_cast<double>(denominator)
            : 0.0;
    }

    [[nodiscard]] friend constexpr bool operator==(const RationalFps&, const RationalFps&) = default;

private:
    [[nodiscard]] static constexpr std::uint32_t greatest_common_divisor(
        std::uint32_t left,
        std::uint32_t right) noexcept {
        while (right != 0) {
            const std::uint32_t remainder = left % right;
            left = right;
            right = remainder;
        }
        return left;
    }
};

/// Converts a frame index to ticks using exact integer math.
/// Rounds half away from zero and saturates to the TimeTicks range on overflow.
/// Returns 0 for an invalid frame rate.
[[nodiscard]] TimeTicks ticks_from_frame(std::int64_t frame, RationalFps fps) noexcept;

/// Checked variant of ticks_from_frame: nullopt for an invalid frame rate or overflow.
[[nodiscard]] std::optional<TimeTicks> try_ticks_from_frame(std::int64_t frame, RationalFps fps) noexcept;

/// Converts ticks to the nearest frame index using exact integer math.
/// Rounds half away from zero and saturates to the frame range on overflow.
/// Returns 0 for an invalid frame rate.
[[nodiscard]] std::int64_t frame_from_ticks(TimeTicks ticks, RationalFps fps) noexcept;

/// Checked variant of frame_from_ticks: nullopt for an invalid frame rate or overflow.
[[nodiscard]] std::optional<std::int64_t> try_frame_from_ticks(TimeTicks ticks, RationalFps fps) noexcept;

/// Exact tick count expressed as seconds. Only the final division is floating point.
[[nodiscard]] double seconds_from_ticks(TimeTicks ticks) noexcept;

} // namespace lunar
