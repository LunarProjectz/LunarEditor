#include <catch2/catch_test_macros.hpp>

#include "lunar/core/values.hpp"

#include <cstddef>
#include <limits>
#include <string>
#include <type_traits>
#include <variant>

namespace {

using lunar::CurveLUT;
using lunar::PropValue;
using lunar::PropValueKind;

static_assert(std::variant_size_v<PropValue> == 7);
static_assert(std::is_same_v<std::variant_alternative_t<0, PropValue>, double>);
static_assert(std::is_same_v<std::variant_alternative_t<1, PropValue>, glm::dvec2>);
static_assert(std::is_same_v<std::variant_alternative_t<2, PropValue>, glm::dvec3>);
static_assert(std::is_same_v<std::variant_alternative_t<3, PropValue>, glm::dvec4>);
static_assert(std::is_same_v<std::variant_alternative_t<4, PropValue>, bool>);
static_assert(std::is_same_v<std::variant_alternative_t<5, PropValue>, std::string>);
static_assert(std::is_same_v<std::variant_alternative_t<6, PropValue>, CurveLUT>);

} // namespace

TEST_CASE("PropValue alternatives keep the schema order", "[core][values]") {
    REQUIRE(PropValue{}.index() == 0);
    REQUIRE(lunar::make_number(1.0).index() == 0);
    REQUIRE(lunar::make_vec2(glm::dvec2{1.0}).index() == 1);
    REQUIRE(lunar::make_vec3(glm::dvec3{1.0}).index() == 2);
    REQUIRE(lunar::make_vec4(glm::dvec4{1.0}).index() == 3);
    REQUIRE(lunar::make_bool(true).index() == 4);
    REQUIRE(lunar::make_text("text").index() == 5);
    REQUIRE(lunar::make_curve(CurveLUT{}).index() == 6);
}

TEST_CASE("PropValue factories select the intended alternative", "[core][values]") {
    const PropValue number = lunar::make_number(2.5);
    REQUIRE(std::holds_alternative<double>(number));
    REQUIRE(std::get<double>(number) == 2.5);
    REQUIRE(lunar::kind(number) == PropValueKind::Number);
    REQUIRE(lunar::kind_name(number) == "number");

    const PropValue vec2 = lunar::make_vec2(glm::dvec2{1.0, 2.0});
    REQUIRE(std::holds_alternative<glm::dvec2>(vec2));
    REQUIRE(lunar::kind(vec2) == PropValueKind::Vec2);
    REQUIRE(lunar::kind_name(vec2) == "vec2");

    const PropValue vec3 = lunar::make_vec3(glm::dvec3{1.0, 2.0, 3.0});
    REQUIRE(std::holds_alternative<glm::dvec3>(vec3));
    REQUIRE(std::get<glm::dvec3>(vec3) == glm::dvec3(1.0, 2.0, 3.0));
    REQUIRE(lunar::kind_name(vec3) == "vec3");

    const PropValue vec4 = lunar::make_vec4(glm::dvec4{1.0, 2.0, 3.0, 4.0});
    REQUIRE(std::holds_alternative<glm::dvec4>(vec4));
    REQUIRE(std::get<glm::dvec4>(vec4) == glm::dvec4(1.0, 2.0, 3.0, 4.0));
    REQUIRE(lunar::kind_name(vec4) == "vec4");

    const PropValue boolean = lunar::make_bool(true);
    REQUIRE(std::holds_alternative<bool>(boolean));
    REQUIRE(std::get<bool>(boolean));
    REQUIRE(lunar::kind(boolean) == PropValueKind::Bool);
    REQUIRE(lunar::kind_name(boolean) == "bool");

    const PropValue text = lunar::make_text("hello");
    REQUIRE(std::holds_alternative<std::string>(text));
    REQUIRE(std::get<std::string>(text) == "hello");
    REQUIRE(lunar::kind(text) == PropValueKind::Text);
    REQUIRE(lunar::kind_name(text) == "text");

    const PropValue curve = lunar::make_curve(CurveLUT{});
    REQUIRE(std::holds_alternative<CurveLUT>(curve));
    REQUIRE(lunar::kind(curve) == PropValueKind::Curve);
    REQUIRE(lunar::kind_name(curve) == "curve");
}

TEST_CASE("PropValue equality compares the active alternative", "[core][values]") {
    REQUIRE(lunar::make_number(1.5) == lunar::make_number(1.5));
    REQUIRE(lunar::make_number(1.5) != lunar::make_number(1.6));
    REQUIRE(lunar::make_bool(true) != lunar::make_bool(false));
    REQUIRE(lunar::make_text("a") == lunar::make_text(std::string{"a"}));
    REQUIRE(lunar::make_text("a") != lunar::make_text("b"));
    REQUIRE(lunar::make_vec2(glm::dvec2{1.0, 2.0}) == lunar::make_vec2(glm::dvec2{1.0, 2.0}));
    REQUIRE(lunar::make_vec2(glm::dvec2{1.0, 2.0}) != lunar::make_vec2(glm::dvec2{1.0, 3.0}));

    // The same numeric-looking payload in different alternatives is not equal.
    REQUIRE(lunar::make_number(0.0) != lunar::make_bool(false));
    REQUIRE(lunar::make_text("0") != lunar::make_number(0.0));
    REQUIRE(lunar::make_curve(CurveLUT{}) != lunar::make_number(0.0));
}

TEST_CASE("CurveLUT defaults to the identity ramp", "[core][values]") {
    const CurveLUT lut;
    REQUIRE(lut.samples.size() == CurveLUT::kSampleCount);
    REQUIRE(lut.samples.front() == 0.0F);
    REQUIRE(lut.samples.back() == 1.0F);
    REQUIRE(lut.all_finite());

    for (std::size_t index = 0; index < CurveLUT::kSampleCount; ++index) {
        CAPTURE(index);
        const float expected =
            static_cast<float>(index) / static_cast<float>(CurveLUT::kSampleCount - 1);
        REQUIRE(lut.samples[index] == expected);
    }
}

TEST_CASE("CurveLUT reports non-finite samples", "[core][values]") {
    CurveLUT lut;
    REQUIRE(lut.all_finite());

    lut.samples[17] = std::numeric_limits<float>::infinity();
    REQUIRE_FALSE(lut.all_finite());

    lut = CurveLUT{};
    lut.samples[200] = std::numeric_limits<float>::quiet_NaN();
    REQUIRE_FALSE(lut.all_finite());

    lut = CurveLUT{};
    lut.samples[0] = -std::numeric_limits<float>::infinity();
    REQUIRE_FALSE(lut.all_finite());
}

TEST_CASE("CurveLUT equality is exact per sample", "[core][values]") {
    CurveLUT lut;
    const CurveLUT copy = lut;
    REQUIRE(copy == lut);

    lut.samples[128] += 1.0F / 1024.0F;
    REQUIRE(lut != copy);

    CurveLUT other;
    other.samples[128] += 1.0F / 1024.0F;
    REQUIRE(lut == other);
}
