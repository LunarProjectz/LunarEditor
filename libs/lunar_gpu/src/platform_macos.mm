#import <AppKit/AppKit.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CATransaction.h>

#include "viewport_platform.hpp"

namespace lunar::gpu {

std::unique_ptr<ViewportSurface> ViewportSurface::create(void* native_view) {
    if (native_view == nullptr || !NSThread.isMainThread) {
        return nullptr;
    }
    NSView* view = (__bridge NSView*)native_view;
    view.wantsLayer = YES;
    CAMetalLayer* layer = [CAMetalLayer layer];
    layer.frame = view.bounds;
    layer.opaque = YES;
    layer.framebufferOnly = YES;
    [view.layer addSublayer:layer];
    return std::unique_ptr<ViewportSurface>(new ViewportSurface((__bridge_retained void*)layer));
}

ViewportSurface::~ViewportSurface() {
    CAMetalLayer* layer = (__bridge_transfer CAMetalLayer*)handle_;
    [layer removeFromSuperlayer];
}

ViewportExtent ViewportSurface::resize(double width, double height, double scale) noexcept {
    if (!(scale > 0.0) || !std::isfinite(scale)) {
        scale = 1.0;
    }
    const ViewportExtent extent = physical_extent(width, height, scale);
    if (extent.width == 0 || extent.height == 0) {
        return {};
    }
    CAMetalLayer* layer = (__bridge CAMetalLayer*)handle_;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    layer.frame = CGRectMake(0, 0, width, height);
    layer.contentsScale = scale;
    // Dawn owns drawableSize and updates it when the render thread configures
    // the swapchain with this physical extent.
    [CATransaction commit];
    return extent;
}

WGPUSurface create_platform_surface(WGPUInstance instance, void* handle) noexcept {
    WGPUSurfaceSourceMetalLayer source = WGPU_SURFACE_SOURCE_METAL_LAYER_INIT;
    source.layer = handle;
    WGPUSurfaceDescriptor descriptor = WGPU_SURFACE_DESCRIPTOR_INIT;
    descriptor.nextInChain = &source.chain;
    return wgpuInstanceCreateSurface(instance, &descriptor);
}

} // namespace lunar::gpu
