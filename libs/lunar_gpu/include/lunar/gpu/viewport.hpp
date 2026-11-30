#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>

#include "lunar/gpu/render_graph.hpp"

namespace lunar::gpu {

struct ViewportExtent {
    std::uint32_t width{0};
    std::uint32_t height{0};
    [[nodiscard]] friend bool operator==(const ViewportExtent&, const ViewportExtent&) = default;
};

struct ViewportView {
    double zoom{0.0}; // 0 fits; 1 displays one composition pixel per logical screen pixel.
    double pan_x{0.0}; // Logical screen pixels measured from the viewport center.
    double pan_y{0.0};
    double device_pixel_ratio{1.0};
    std::uint32_t channels{0xf}; // R/G/B/A use bits 0/1/2/3.
    bool checkerboard{true};
};

[[nodiscard]] double viewport_zoom(
    ViewportExtent surface, ViewportExtent composition, const ViewportView& view) noexcept;

/// UI-thread owner of the native presentation layer. Destroy after the renderer.
class ViewportSurface {
public:
    /// A Qt native window ID as a pointer (NSView on macOS, HWND on Windows).
    [[nodiscard]] static std::unique_ptr<ViewportSurface> create(void* native_view);
    ~ViewportSurface();
    ViewportSurface(const ViewportSurface&) = delete;
    ViewportSurface& operator=(const ViewportSurface&) = delete;

    [[nodiscard]] ViewportExtent resize(
        double logical_width, double logical_height, double device_pixel_ratio) noexcept;

private:
    explicit ViewportSurface(void* handle) noexcept : handle_(handle) {}
    friend class ViewportRenderer;
    void* handle_;
};

struct ViewportFrame {
    bool presented{false};
    double frame_ms{0.0}; // CPU wall time for acquisition, submission and present.
};

/// Render-thread owner of the Dawn surface, device, and graph executor.
class ViewportRenderer {
public:
    [[nodiscard]] static std::unique_ptr<ViewportRenderer> create(
        const ViewportSurface& surface, std::filesystem::path shader_directory);
    ~ViewportRenderer();
    ViewportRenderer(const ViewportRenderer&) = delete;
    ViewportRenderer& operator=(const ViewportRenderer&) = delete;

    /// The graph must have its final display transform enabled. The surface
    /// uses physical pixels; composition is the full-resolution source size.
    [[nodiscard]] ViewportFrame present(
        const RenderGraph& graph, ViewportExtent surface, ViewportExtent composition,
        const ViewportView& view);

private:
    struct Impl;
    explicit ViewportRenderer(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace lunar::gpu
