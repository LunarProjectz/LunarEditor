#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include <webgpu/webgpu.h>

namespace lunar::gpu {

struct GpuDeviceInfo {
    std::string vendor;
    std::string architecture;
    std::string device;
    std::string description;
    WGPUBackendType backend{WGPUBackendType_Undefined};
    WGPUAdapterType adapter_type{WGPUAdapterType_Unknown};
    std::uint32_t vendor_id{0};
    std::uint32_t device_id{0};
    bool fallback{false};
};

/// Owns a Dawn instance/adapter/device/queue for headless rendering.
class GpuDevice {
public:
    [[nodiscard]] static std::unique_ptr<GpuDevice> create_headless(
        WGPUBackendType backend = WGPUBackendType_Undefined);
    ~GpuDevice();

    GpuDevice(GpuDevice&&) = delete;
    GpuDevice& operator=(GpuDevice&&) = delete;
    GpuDevice(const GpuDevice&) = delete;
    GpuDevice& operator=(const GpuDevice&) = delete;

    [[nodiscard]] WGPUInstance instance() const noexcept;
    [[nodiscard]] WGPUAdapter adapter() const noexcept;
    [[nodiscard]] WGPUDevice device() const noexcept;
    [[nodiscard]] WGPUQueue queue() const noexcept;
    [[nodiscard]] const GpuDeviceInfo& info() const noexcept;

    /// Delivers pending instance callbacks such as device-lost. Call once per
    /// frame when the caller owns an event loop.
    void poll_events() const noexcept;

private:
    GpuDevice(
        WGPUInstance instance,
        WGPUAdapter adapter,
        WGPUDevice device,
        WGPUQueue queue,
        GpuDeviceInfo info);

    WGPUInstance instance_{nullptr};
    WGPUAdapter adapter_{nullptr};
    WGPUDevice device_{nullptr};
    WGPUQueue queue_{nullptr};
    GpuDeviceInfo info_;
};

} // namespace lunar::gpu
