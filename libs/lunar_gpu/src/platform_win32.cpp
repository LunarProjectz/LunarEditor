#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "viewport_platform.hpp"

namespace lunar::gpu {

std::unique_ptr<ViewportSurface> ViewportSurface::create(void* native_view) {
    if (native_view == nullptr || !IsWindow(static_cast<HWND>(native_view))) {
        return nullptr;
    }
    return std::unique_ptr<ViewportSurface>(new ViewportSurface(native_view));
}

ViewportSurface::~ViewportSurface() = default;

ViewportExtent ViewportSurface::resize(double width, double height, double scale) noexcept {
    return physical_extent(width, height, scale);
}

WGPUSurface create_platform_surface(WGPUInstance instance, void* handle) noexcept {
    WGPUSurfaceSourceWindowsHWND source = WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
    source.hwnd = handle;
    source.hinstance = GetModuleHandleW(nullptr);
    WGPUSurfaceDescriptor descriptor = WGPU_SURFACE_DESCRIPTOR_INIT;
    descriptor.nextInChain = &source.chain;
    return wgpuInstanceCreateSurface(instance, &descriptor);
}

} // namespace lunar::gpu
#endif
