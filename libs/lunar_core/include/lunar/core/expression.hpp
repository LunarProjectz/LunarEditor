#pragma once

#include <optional>

#include "lunar/core/keyframe.hpp"
#include "lunar/core/time.hpp"
#include "lunar/core/values.hpp"

namespace lunar {

/// Bridge between the evaluator and an expression runtime.
///
/// The evaluator owns no script engine: M6.3 embeds QuickJS behind an
/// implementation of this interface, while tests and headless tools can supply
/// their own. `evaluate` receives the property, the evaluation time, and the
/// already-computed keyframe/base value ("pre-expression value") so scripts can
/// read `value` without re-entering the evaluator.
///
/// Returning `std::nullopt` (or a value of a different kind, or a value that
/// fails validation) makes the evaluator fall back to the pre-expression value.
class ExprEvalContext {
public:
    virtual ~ExprEvalContext() = default;

    [[nodiscard]] virtual std::optional<PropValue> evaluate(
        const AnimatedProperty& property,
        TimeTicks time,
        const PropValue& pre_expression_value) const noexcept = 0;
};

} // namespace lunar
