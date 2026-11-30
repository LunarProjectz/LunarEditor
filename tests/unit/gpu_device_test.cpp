#include <catch2/catch_test_macros.hpp>

#include "lunar/gpu/device.hpp"

TEST_CASE("Headless Dawn device initializes", "[gpu][device]") {
    const auto device = lunar::gpu::GpuDevice::create_headless();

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
    const auto device = lunar::gpu::GpuDevice::create_headless(native_backend);

    REQUIRE(device != nullptr);
    REQUIRE(device->info().backend == native_backend);
}
