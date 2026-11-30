#include <catch2/catch_test_macros.hpp>

#include "lunar/core/evaluator.hpp"
#include "lunar/core/expression.hpp"
#include "lunar/core/keyframe.hpp"
#include "lunar/core/time.hpp"
#include "lunar/core/values.hpp"

#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace {

using lunar::AnimatedProperty;
using lunar::ExprEvalContext;
using lunar::Keyframe;
using lunar::PropValue;
using lunar::TimeTicks;

constexpr TimeTicks kSecond = lunar::kTicksPerSecond;

[[nodiscard]] bool near(double actual, double expected, double tolerance = 1.0e-9) {
    return std::fabs(actual - expected) <= tolerance;
}

[[nodiscard]] Keyframe make_key(TimeTicks time, PropValue value) {
    Keyframe keyframe;
    keyframe.time = time;
    keyframe.value = std::move(value);
    return keyframe;
}

/// Minimal expression runtime stub: records how it was called and returns a
/// fixed optional result.
class StubContext final : public ExprEvalContext {
public:
    explicit StubContext(std::optional<PropValue> result) : result_(std::move(result)) {}

    [[nodiscard]] std::optional<PropValue> evaluate(
        const AnimatedProperty& property,
        TimeTicks time,
        const PropValue& pre_expression_value) const noexcept override {
        ++calls;
        last_time = time;
        last_match_name = property.match_name;
        if (const double* number = std::get_if<double>(&pre_expression_value)) {
            saw_numeric_pre_value = true;
            last_pre_number = *number;
        }
        return result_;
    }

    mutable int calls{0};
    mutable TimeTicks last_time{0};
    mutable bool saw_numeric_pre_value{false};
    mutable double last_pre_number{0.0};
    mutable std::string last_match_name;

private:
    std::optional<PropValue> result_;
};

[[nodiscard]] AnimatedProperty animated_number_property() {
    AnimatedProperty property;
    property.match_name = "lunar.test.opacity";
    property.base_value = lunar::make_number(0.0);
    property.keyframes = {
        make_key(0, lunar::make_number(0.0)),
        make_key(kSecond, lunar::make_number(100.0)),
    };
    property.expression_js = "value + 1";
    property.expression_enabled = true;
    return property;
}

[[nodiscard]] double number_of(const PropValue& value) {
    return std::get<double>(value);
}

} // namespace

static_assert(std::has_virtual_destructor_v<ExprEvalContext>);
static_assert(std::is_abstract_v<ExprEvalContext>);

TEST_CASE("Expression results override the keyframe value", "[core][expression]") {
    const AnimatedProperty property = animated_number_property();
    const StubContext context{lunar::make_number(1234.0)};

    const PropValue value = lunar::evaluate_property(property, kSecond / 2, &context);
    REQUIRE(number_of(value) == 1234.0);
    REQUIRE(context.calls == 1);
    REQUIRE(context.last_time == kSecond / 2);
    REQUIRE(context.last_match_name == "lunar.test.opacity");
    REQUIRE(context.saw_numeric_pre_value);
    REQUIRE(near(context.last_pre_number, 50.0));
}

TEST_CASE("Expressions evaluate against the base value when unanimated", "[core][expression]") {
    AnimatedProperty property;
    property.match_name = "lunar.test.base";
    property.base_value = lunar::make_number(5.0);
    property.expression_js = "value";
    property.expression_enabled = true;

    const StubContext context{std::nullopt};
    const PropValue value = lunar::evaluate_property(property, 123, &context);
    REQUIRE(number_of(value) == 5.0);
    REQUIRE(context.calls == 1);
    REQUIRE(near(context.last_pre_number, 5.0));
}

TEST_CASE("Disabled expressions skip the context", "[core][expression]") {
    AnimatedProperty property = animated_number_property();
    property.expression_enabled = false;

    const StubContext context{lunar::make_number(1234.0)};
    const PropValue value = lunar::evaluate_property(property, kSecond / 2, &context);
    REQUIRE(number_of(value) == 50.0);
    REQUIRE(context.calls == 0);
}

TEST_CASE("Empty expression source skips the context", "[core][expression]") {
    AnimatedProperty property = animated_number_property();
    property.expression_js.clear();

    const StubContext context{lunar::make_number(1234.0)};
    REQUIRE(number_of(lunar::evaluate_property(property, kSecond / 2, &context)) == 50.0);
    REQUIRE(context.calls == 0);
}

TEST_CASE("A null context skips the expression pass", "[core][expression]") {
    const AnimatedProperty property = animated_number_property();
    REQUIRE(number_of(lunar::evaluate_property(property, kSecond / 2, nullptr)) == 50.0);
    REQUIRE(number_of(lunar::evaluate_property(property, kSecond / 2)) == 50.0);
}

TEST_CASE("Results of the wrong kind fall back", "[core][expression]") {
    const AnimatedProperty property = animated_number_property();
    const StubContext context{lunar::make_vec3(glm::dvec3{1.0, 2.0, 3.0})};

    const PropValue value = lunar::evaluate_property(property, kSecond / 2, &context);
    REQUIRE(lunar::kind(value) == lunar::PropValueKind::Number);
    REQUIRE(number_of(value) == 50.0);
}

TEST_CASE("Invalid results fall back", "[core][expression]") {
    const AnimatedProperty property = animated_number_property();

    const StubContext nan_context{
        lunar::make_number(std::numeric_limits<double>::quiet_NaN())};
    REQUIRE(number_of(lunar::evaluate_property(property, kSecond / 2, &nan_context)) == 50.0);

    lunar::CurveLUT broken_curve;
    broken_curve.samples[7] = std::numeric_limits<float>::infinity();
    AnimatedProperty curve_property;
    curve_property.match_name = "lunar.test.curve";
    curve_property.base_value = lunar::make_curve(lunar::CurveLUT{});
    curve_property.keyframes = {
        make_key(0, lunar::make_curve(lunar::CurveLUT{})),
        make_key(kSecond, lunar::make_curve(broken_curve)),
    };
    curve_property.expression_js = "curve";
    curve_property.expression_enabled = true;

    const StubContext broken_curve_context{lunar::make_curve(broken_curve)};
    const PropValue curve_value =
        lunar::evaluate_property(curve_property, kSecond / 2, &broken_curve_context);
    REQUIRE(lunar::kind(curve_value) == lunar::PropValueKind::Curve);
    REQUIRE(curve_value == lunar::make_curve(lunar::CurveLUT{}));
}

TEST_CASE("Missing results fall back", "[core][expression]") {
    const AnimatedProperty property = animated_number_property();
    const StubContext context{std::nullopt};

    REQUIRE(number_of(lunar::evaluate_property(property, kSecond / 2, &context)) == 50.0);
    REQUIRE(context.calls == 1);
}

TEST_CASE("Text expressions override text values", "[core][expression]") {
    AnimatedProperty property;
    property.match_name = "lunar.test.text";
    property.base_value = lunar::make_text("base");
    property.expression_js = "\"hello\"";
    property.expression_enabled = true;

    const StubContext context{lunar::make_text("hello")};
    REQUIRE(lunar::evaluate_property(property, 0, &context) == lunar::make_text("hello"));
}

TEST_CASE("Value-only evaluation never calls the context", "[core][expression]") {
    const AnimatedProperty property = animated_number_property();
    const StubContext context{lunar::make_number(1234.0)};

    const PropValue value = lunar::evaluate_property_value_only(property, kSecond / 2);
    REQUIRE(number_of(value) == 50.0);
    REQUIRE(context.calls == 0);
}

TEST_CASE("try_evaluate_property returns nullopt for invalid final values", "[core][expression]") {
    AnimatedProperty invalid;
    invalid.match_name = "lunar.test.invalid";
    invalid.base_value = lunar::make_number(std::numeric_limits<double>::quiet_NaN());
    REQUIRE_FALSE(lunar::try_evaluate_property(invalid, 0).has_value());
    REQUIRE_FALSE(lunar::try_evaluate_property(invalid, 0, nullptr).has_value());

    const AnimatedProperty valid = animated_number_property();
    REQUIRE(lunar::try_evaluate_property(valid, kSecond / 2).has_value());
    REQUIRE(near(number_of(*lunar::try_evaluate_property(valid, kSecond / 2)), 50.0));
}

TEST_CASE("try_evaluate_property accepts valid expression results", "[core][expression]") {
    const AnimatedProperty property = animated_number_property();
    const StubContext context{lunar::make_number(7.0)};

    const std::optional<PropValue> value =
        lunar::try_evaluate_property(property, kSecond / 2, &context);
    REQUIRE(value.has_value());
    REQUIRE(number_of(*value) == 7.0);
}

TEST_CASE("Invalid expression results still fall back for try_evaluate_property", "[core][expression]") {
    const AnimatedProperty property = animated_number_property();
    const StubContext context{lunar::make_number(std::numeric_limits<double>::infinity())};

    const std::optional<PropValue> value =
        lunar::try_evaluate_property(property, kSecond / 2, &context);
    REQUIRE(value.has_value());
    REQUIRE(number_of(*value) == 50.0);
}

TEST_CASE("Expressions see held values", "[core][expression]") {
    AnimatedProperty property;
    property.match_name = "lunar.test.hold";
    property.base_value = lunar::make_number(0.0);
    Keyframe held = make_key(0, lunar::make_number(10.0));
    held.out_interp = lunar::InterpMode::Hold;
    property.keyframes = {held, make_key(kSecond, lunar::make_number(20.0))};
    property.expression_js = "value";
    property.expression_enabled = true;

    const StubContext context{std::nullopt};
    REQUIRE(number_of(lunar::evaluate_property(property, kSecond / 2, &context)) == 10.0);
    REQUIRE(near(context.last_pre_number, 10.0));
}
