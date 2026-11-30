#include <catch2/catch_test_macros.hpp>

#include "lunar/core/time.hpp"

#include <cmath>
#include <cstdint>
#include <limits>

namespace {

using lunar::RationalFps;
using lunar::TimeTicks;

[[nodiscard]] bool is_close(double left, double right) {
    return std::abs(left - right) < 1e-12;
}

} // namespace

TEST_CASE("Integral frame rates convert to exact tick counts", "[core][time]") {
    for (const std::uint32_t fps : {24u, 25u, 30u, 48u, 50u, 60u, 120u, 240u}) {
        CAPTURE(fps);
        const RationalFps rate{fps, 1};
        const TimeTicks ticks_per_frame =
            lunar::kTicksPerSecond / static_cast<TimeTicks>(fps);

        REQUIRE(rate.is_valid());
        REQUIRE(lunar::ticks_from_frame(1, rate) == ticks_per_frame);
        REQUIRE(lunar::ticks_from_frame(-1, rate) == -ticks_per_frame);
        REQUIRE(lunar::ticks_from_frame(static_cast<std::int64_t>(fps), rate)
                == lunar::kTicksPerSecond);
        REQUIRE(lunar::ticks_from_frame(0, rate) == 0);
    }
}

TEST_CASE("Rational frame rates are reduced and classified", "[core][time]") {
    REQUIRE(RationalFps{} == RationalFps{24, 1});
    REQUIRE(RationalFps{48, 2} == RationalFps{24, 1});
    REQUIRE(RationalFps{60000, 2002} == RationalFps{30000, 1001});
    REQUIRE(RationalFps{1, 1}.numerator == 1);
    REQUIRE(RationalFps{1, 1}.denominator == 1);

    const RationalFps ntsc{30000, 1001};
    REQUIRE(ntsc.is_valid());
    REQUIRE(ntsc.is_ntsc());
    REQUIRE(is_close(ntsc.value(), 29.97002997002997));
    REQUIRE(RationalFps{24000, 1001}.is_ntsc());
    REQUIRE(RationalFps{60000, 1001}.is_ntsc());
    REQUIRE_FALSE(RationalFps{24, 1}.is_ntsc());
    REQUIRE_FALSE(RationalFps{25, 1}.is_ntsc());
}

TEST_CASE("A zero denominator normalizes to the invalid frame rate", "[core][time]") {
    const RationalFps zero_denominator{48, 0};
    REQUIRE(zero_denominator == RationalFps{0, 1});
    REQUIRE(zero_denominator.numerator == 0);
    REQUIRE(zero_denominator.denominator == 1);
    REQUIRE_FALSE(zero_denominator.is_valid());
    REQUIRE_FALSE(zero_denominator.is_ntsc());
    REQUIRE(zero_denominator.value() == 0.0);
    REQUIRE(RationalFps{0, 5} == RationalFps{0, 1});
    REQUIRE_FALSE(RationalFps{0, 1}.is_valid());
}

TEST_CASE("NTSC rates stay exact across 1001 seconds", "[core][time]") {
    const RationalFps rate_24{24000, 1001};
    const RationalFps rate_30{30000, 1001};
    const RationalFps rate_60{60000, 1001};

    REQUIRE(lunar::ticks_from_frame(24000, rate_24) == lunar::kTicksPerSecond * 1001);
    REQUIRE(lunar::ticks_from_frame(30000, rate_30) == lunar::kTicksPerSecond * 1001);
    REQUIRE(lunar::ticks_from_frame(60000, rate_60) == lunar::kTicksPerSecond * 1001);

    REQUIRE(lunar::ticks_from_frame(1, rate_24) == 10'594'584);
    REQUIRE(lunar::ticks_from_frame(1, rate_30) == 8'475'667);
    REQUIRE(lunar::ticks_from_frame(2, rate_30) == 16'951'334);
    REQUIRE(lunar::ticks_from_frame(1, rate_60) == 4'237'834);
}

TEST_CASE("Half-tick values round away from zero", "[core][time]") {
    const RationalFps rate{1024, 1};
    REQUIRE(lunar::ticks_from_frame(1, rate) == 248'063);
    REQUIRE(lunar::ticks_from_frame(-1, rate) == -248'063);

    const RationalFps half_rate{1, 2};
    REQUIRE(lunar::ticks_from_frame(1, half_rate) == 508'032'000);
    REQUIRE(lunar::frame_from_ticks(254'016'000, half_rate) == 1);
    REQUIRE(lunar::frame_from_ticks(-254'016'000, half_rate) == -1);
    REQUIRE(lunar::frame_from_ticks(127'008'000, half_rate) == 0);
    REQUIRE(lunar::frame_from_ticks(-127'008'000, half_rate) == 0);
}

TEST_CASE("Negative frames and ticks stay symmetric", "[core][time]") {
    for (const std::uint32_t fps : {24u, 25u, 30u, 60u, 240u}) {
        CAPTURE(fps);
        const RationalFps rate{fps, 1};
        for (const std::int64_t frame : {std::int64_t{1}, std::int64_t{7}, std::int64_t{1000}}) {
            CAPTURE(frame);
            const TimeTicks positive = lunar::ticks_from_frame(frame, rate);
            REQUIRE(lunar::ticks_from_frame(-frame, rate) == -positive);
            REQUIRE(lunar::frame_from_ticks(positive, rate) == frame);
            REQUIRE(lunar::frame_from_ticks(-positive, rate) == -frame);
        }
    }

    const RationalFps ntsc{30000, 1001};
    for (const std::int64_t frame : {-30000, -1, 0, 1, 30000}) {
        CAPTURE(frame);
        REQUIRE(lunar::frame_from_ticks(lunar::ticks_from_frame(frame, ntsc), ntsc) == frame);
    }
}

TEST_CASE("Frame conversion round trips at integral rates", "[core][time]") {
    for (const std::uint32_t fps : {24u, 25u, 30u, 48u, 50u, 60u, 120u, 240u}) {
        CAPTURE(fps);
        const RationalFps rate{fps, 1};
        for (const std::int64_t frame : {-240, -1, 0, 1, 240, 100'000}) {
            CAPTURE(frame);
            REQUIRE(lunar::frame_from_ticks(lunar::ticks_from_frame(frame, rate), rate) == frame);
        }
    }
}

TEST_CASE("Invalid frame rates yield zero and no exact result", "[core][time]") {
    for (const RationalFps rate : {RationalFps{0, 1}, RationalFps{0, 5}, RationalFps{1, 0}}) {
        CAPTURE(rate.numerator, rate.denominator);
        REQUIRE_FALSE(rate.is_valid());
        REQUIRE(lunar::ticks_from_frame(7, rate) == 0);
        REQUIRE(lunar::ticks_from_frame(-7, rate) == 0);
        REQUIRE(lunar::frame_from_ticks(lunar::kTicksPerSecond, rate) == 0);
        REQUIRE_FALSE(lunar::try_ticks_from_frame(7, rate).has_value());
        REQUIRE_FALSE(lunar::try_frame_from_ticks(lunar::kTicksPerSecond, rate).has_value());
    }
}

TEST_CASE("Overflow saturates and checked conversions report failure", "[core][time]") {
    constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
    constexpr std::int64_t kMin = std::numeric_limits<std::int64_t>::min();

    REQUIRE(lunar::ticks_from_frame(kMax, RationalFps{1, 1}) == kMax);
    REQUIRE(lunar::ticks_from_frame(kMin, RationalFps{1, 1}) == kMin);
    REQUIRE(lunar::ticks_from_frame(kMax, RationalFps{24, 1}) == kMax);
    REQUIRE(lunar::ticks_from_frame(kMin, RationalFps{24, 1}) == kMin);

    const RationalFps widest{std::numeric_limits<std::uint32_t>::max(), 1};
    REQUIRE(lunar::frame_from_ticks(kMax, widest) == kMax);
    REQUIRE(lunar::frame_from_ticks(kMin, widest) == kMin);

    REQUIRE_FALSE(lunar::try_ticks_from_frame(kMax, RationalFps{1, 1}).has_value());
    REQUIRE_FALSE(lunar::try_ticks_from_frame(kMin, RationalFps{1, 1}).has_value());
    REQUIRE_FALSE(lunar::try_frame_from_ticks(kMax, widest).has_value());
    REQUIRE_FALSE(lunar::try_frame_from_ticks(kMin, widest).has_value());

    REQUIRE(lunar::try_ticks_from_frame(3, RationalFps{24, 1}).has_value());
    REQUIRE(lunar::try_frame_from_ticks(kMax, RationalFps{24, 1}).has_value());
}

TEST_CASE("Seconds conversion divides ticks by the tick rate", "[core][time]") {
    REQUIRE(lunar::seconds_from_ticks(0) == 0.0);
    REQUIRE(lunar::seconds_from_ticks(lunar::kTicksPerSecond) == 1.0);
    REQUIRE(lunar::seconds_from_ticks(-lunar::kTicksPerSecond) == -1.0);
    REQUIRE(lunar::seconds_from_ticks(lunar::kTicksPerSecond / 2) == 0.5);
    REQUIRE(lunar::seconds_from_ticks(lunar::kTicksPerSecond * 3600) == 3600.0);
    REQUIRE(lunar::seconds_from_ticks(1) > 0.0);
}
