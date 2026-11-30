#include "lunar/gpu/viewport.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include "lunar/gpu/device.hpp"
#include "lunar/gpu/render_executor.hpp"
#include "lunar/gpu/texture_pool.hpp"
#include "viewport_platform.hpp"

namespace lunar::gpu {

double viewport_zoom(ViewportExtent surface, ViewportExtent composition, const ViewportView& view) noexcept {
    if (surface.width == 0 || surface.height == 0
        || composition.width == 0 || composition.height == 0) {
        return 0.0;
    }
    if (std::isfinite(view.zoom) && view.zoom > 0.0) {
        return std::clamp(view.zoom, 0.01, 32.0);
    }
    const double scale = std::isfinite(view.device_pixel_ratio) && view.device_pixel_ratio > 0.0
        ? view.device_pixel_ratio : 1.0;
    const double width = std::max(1.0, surface.width / scale - 24.0);
    const double height = std::max(1.0, surface.height / scale - 24.0);
    return std::min(width / composition.width, height / composition.height);
}

#if !defined(__APPLE__) && !defined(_WIN32)
std::unique_ptr<ViewportSurface> ViewportSurface::create(void*) { return nullptr; }
ViewportSurface::~ViewportSurface() = default;
ViewportExtent ViewportSurface::resize(double, double, double) noexcept { return {}; }
WGPUSurface create_platform_surface(WGPUInstance, void*) noexcept { return nullptr; }
#endif

struct ViewportRenderer::Impl {
    using Clock = std::chrono::steady_clock;

    std::unique_ptr<GpuDevice> device;
    std::unique_ptr<TexturePool> textures;
    std::unique_ptr<RenderExecutor> executor;
    void* native_handle{nullptr};
    WGPUSurface surface{nullptr};
    WGPUTextureFormat format{WGPUTextureFormat_Undefined};
    WGPUCompositeAlphaMode alpha_mode{WGPUCompositeAlphaMode_Auto};
    ViewportExtent configured;
#ifndef NDEBUG
    Clock::time_point next_reload{};
#endif

    ~Impl() { release_surface(); }

    void release_surface() noexcept {
        if (surface != nullptr) {
            if (configured != ViewportExtent{}) {
                wgpuSurfaceUnconfigure(surface);
            }
            wgpuSurfaceRelease(surface);
            surface = nullptr;
        }
        configured = {};
    }

    void setup_surface() {
        release_surface();
        surface = create_platform_surface(device->instance(), native_handle);
        if (surface == nullptr) {
            throw std::runtime_error("Dawn could not create the native viewport surface");
        }
        WGPUSurfaceCapabilities capabilities = WGPU_SURFACE_CAPABILITIES_INIT;
        if (wgpuSurfaceGetCapabilities(surface, device->adapter(), &capabilities) != WGPUStatus_Success) {
            throw std::runtime_error("the native viewport is incompatible with the Dawn adapter");
        }
        const auto formats = std::span(capabilities.formats, capabilities.formatCount);
        format = WGPUTextureFormat_Undefined;
        for (const auto candidate : {WGPUTextureFormat_BGRA8Unorm, WGPUTextureFormat_RGBA8Unorm}) {
            if (std::ranges::find(formats, candidate) != formats.end()) {
                format = candidate;
                break;
            }
        }
        const auto alpha = std::span(capabilities.alphaModes, capabilities.alphaModeCount);
        alpha_mode = std::ranges::find(alpha, WGPUCompositeAlphaMode_Opaque) != alpha.end()
            ? WGPUCompositeAlphaMode_Opaque : WGPUCompositeAlphaMode_Auto;
        wgpuSurfaceCapabilitiesFreeMembers(capabilities);
        if (format == WGPUTextureFormat_Undefined) {
            throw std::runtime_error("the native viewport has no display-encoded 8-bit surface format");
        }
    }

    void configure(ViewportExtent extent) {
        WGPULimits limits = WGPU_LIMITS_INIT;
        if (wgpuDeviceGetLimits(device->device(), &limits) != WGPUStatus_Success
            || extent.width > limits.maxTextureDimension2D || extent.height > limits.maxTextureDimension2D) {
            throw std::runtime_error("the native viewport size exceeds the Dawn device limits");
        }
        WGPUSurfaceConfiguration config = WGPU_SURFACE_CONFIGURATION_INIT;
        config.device = device->device();
        config.format = format;
        config.width = extent.width;
        config.height = extent.height;
        config.alphaMode = alpha_mode;
        config.presentMode = WGPUPresentMode_Fifo;
        wgpuSurfaceConfigure(surface, &config);
        configured = extent;
    }
};

std::unique_ptr<ViewportRenderer> ViewportRenderer::create(
    const ViewportSurface& surface, std::filesystem::path shader_directory) {
#if defined(__APPLE__)
    constexpr auto backend = WGPUBackendType_Metal;
#elif defined(_WIN32)
    constexpr auto backend = WGPUBackendType_D3D12;
#else
    constexpr auto backend = WGPUBackendType_Undefined;
#endif
    auto impl = std::make_unique<Impl>();
    impl->native_handle = surface.handle_;
    impl->device = GpuDevice::create_headless(backend);
    impl->setup_surface();
    impl->textures = std::make_unique<TexturePool>(impl->device->device());
    impl->executor = RenderExecutor::create(*impl->device, *impl->textures, std::move(shader_directory));
    return std::unique_ptr<ViewportRenderer>(new ViewportRenderer(std::move(impl)));
}

ViewportRenderer::ViewportRenderer(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
ViewportRenderer::~ViewportRenderer() = default;

ViewportFrame ViewportRenderer::present(
    const RenderGraph& graph, ViewportExtent extent, ViewportExtent composition, const ViewportView& view) {
    using Clock = Impl::Clock;
    const auto start = Clock::now();
    if (extent.width == 0 || extent.height == 0) {
        return {};
    }
    impl_->device->poll_events();
#ifndef NDEBUG
    if (start >= impl_->next_reload) {
        (void)impl_->executor->reload_shaders();
        impl_->next_reload = start + std::chrono::milliseconds(250);
    }
#endif
    if (extent != impl_->configured) {
        impl_->configure(extent);
    }
    WGPUSurfaceTexture current = WGPU_SURFACE_TEXTURE_INIT;
    wgpuSurfaceGetCurrentTexture(impl_->surface, &current);
    const std::unique_ptr<std::remove_pointer_t<WGPUTexture>, decltype(&wgpuTextureRelease)> texture(
        current.texture, &wgpuTextureRelease);
    switch (current.status) {
    case WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal:
    case WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal:
        break;
    case WGPUSurfaceGetCurrentTextureStatus_Timeout:
        return {};
    case WGPUSurfaceGetCurrentTextureStatus_Outdated:
        wgpuSurfaceUnconfigure(impl_->surface);
        impl_->configured = {};
        return {};
    case WGPUSurfaceGetCurrentTextureStatus_Lost:
        impl_->setup_surface();
        return {};
    default:
        throw std::runtime_error("Dawn could not acquire the native viewport drawable");
    }
    if (!texture) {
        throw std::runtime_error("Dawn returned an empty viewport drawable");
    }
    const std::unique_ptr<std::remove_pointer_t<WGPUTextureView>, decltype(&wgpuTextureViewRelease)> target(
        wgpuTextureCreateView(texture.get(), nullptr), &wgpuTextureViewRelease);
    impl_->executor->render_to_view(graph, target.get(), impl_->format, extent, composition, view);
    const bool presented = wgpuSurfacePresent(impl_->surface) == WGPUStatus_Success;
    return {presented, std::chrono::duration<double, std::milli>(Clock::now() - start).count()};
}

} // namespace lunar::gpu
