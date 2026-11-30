#include <catch2/catch_test_macros.hpp>

#include "lunar/gpu/device.hpp"

#include <memory>
#include <stdexcept>

TEST_CASE("Headless Dawn device initializes", "[gpu][device]") {
    std::unique_ptr<lunar::gpu::GpuDevice> device;
    try {
        device = lunar::gpu::GpuDevice::create_headless();
    } catch (const std::exception&) {
        SKIP("no Dawn GPU adapter is available");
    }

    REQUIRE(device != nullptr);
    REQUIRE(device->instance() != nullptr);
    REQUIRE(device->adapter() != nullptr);
    REQUIRE(device->device() != nullptr);
    REQUIRE(device->queue() != nullptr);
    REQUIRE(device->info().backend != WGPUBackendType_Undefined);

#if defined(__APPLE__)
    REQUIRE(device->info().backend == WGPUBackendType_Metal);
#endif
}

#if defined(__APPLE__)
constexpr WGPUBackendType native_backend = WGPUBackendType_Metal;
#elif defined(_WIN32)
constexpr WGPUBackendType native_backend = WGPUBackendType_D3D12;
#elif defined(__linux__)
constexpr WGPUBackendType native_backend = WGPUBackendType_Vulkan;
#else
constexpr WGPUBackendType native_backend = WGPUBackendType_Undefined;
#endif

TEST_CASE("Headless device honors an explicit backend", "[gpu][device]") {
    if (native_backend == WGPUBackendType_Undefined) {
        SUCCEED("no native backend configured for this platform");
        return;
    }
    std::unique_ptr<lunar::gpu::GpuDevice> device;
    try {
        device = lunar::gpu::GpuDevice::create_headless(native_backend);
    } catch (const std::exception&) {
        SKIP("the requested Dawn backend is unavailable");
    }

    REQUIRE(device != nullptr);
    REQUIRE(device->info().backend == native_backend);
}
