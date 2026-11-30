#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

#include <webgpu/webgpu.h>

#include "lunar/gpu/viewport.hpp"

namespace lunar::gpu {

[[nodiscard]] inline ViewportExtent physical_extent(double width, double height, double scale) noexcept {
    if (!std::isfinite(scale) || scale <= 0.0) {
        scale = 1.0;
    }
    const auto pixels = [scale](double logical) -> std::uint32_t {
        const double product = logical * scale;
        if (!std::isfinite(product) || product <= 0.0) {
            return 0;
        }
        return static_cast<std::uint32_t>(std::clamp(
            std::round(product), 1.0,
            static_cast<double>(std::numeric_limits<std::uint32_t>::max())));
    };
    return {pixels(width), pixels(height)};
}

[[nodiscard]] WGPUSurface create_platform_surface(WGPUInstance instance, void* handle) noexcept;

} // namespace lunar::gpu
