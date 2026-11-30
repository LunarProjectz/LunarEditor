#include <catch2/catch_test_macros.hpp>

#include "lunar/gpu/device.hpp"
#include "lunar/gpu/texture_pool.hpp"

#include <array>
#include <thread>
#include <vector>

TEST_CASE("Texture pool reuses released textures", "[gpu][pool]") {
    const auto device = lunar::gpu::GpuDevice::create_headless();
    lunar::gpu::TexturePool pool(device->device(), 1024 * 1024);

    lunar::gpu::TextureDesc desc;
    desc.width = 64;
    desc.height = 64;
    desc.label = "reuse";
    {
        const auto lease = pool.acquire(desc);
        REQUIRE(lease);
        REQUIRE(lease.bytes() == 64ULL * 64ULL * 8ULL);
        REQUIRE_FALSE(lease.reused());
        REQUIRE(pool.stats().created == 1);
        REQUIRE(pool.stats().leased == 1);
    }

    REQUIRE(pool.stats().cached == 1);
    {
        const auto lease = pool.acquire(desc);
        REQUIRE(lease);
        REQUIRE(lease.reused());
        REQUIRE(pool.stats().reused == 1);
    }
}

TEST_CASE("Texture pool retains multiple targets of one descriptor", "[gpu][pool]") {
    const auto device = lunar::gpu::GpuDevice::create_headless();
    lunar::gpu::TexturePool pool(device->device(), 1024 * 1024);
    lunar::gpu::TextureDesc desc;
    desc.width = 32;
    desc.height = 32;
    {
        std::array<lunar::gpu::TextureLease, 4> leases;
        for (auto& lease : leases) {
            lease = pool.acquire(desc);
            REQUIRE(lease);
            REQUIRE_FALSE(lease.reused());
        }
    }
    REQUIRE(pool.stats().cached == 4);
    {
        std::array<lunar::gpu::TextureLease, 4> leases;
        for (auto& lease : leases) {
            lease = pool.acquire(desc);
            REQUIRE(lease);
            REQUIRE(lease.reused());
        }
    }
    REQUIRE(pool.stats().created == 4);
    pool.trim(2 * 32 * 32 * 8);
    REQUIRE(pool.stats().cached == 2);
    desc.mip_level_count = 33;
    REQUIRE_FALSE(pool.acquire(desc));
}

TEST_CASE("Texture pool evicts least-recently-used entries", "[gpu][pool]") {
    const auto device = lunar::gpu::GpuDevice::create_headless();
    lunar::gpu::TextureDesc desc;
    desc.width = 16;
    desc.height = 16;
    lunar::gpu::TexturePool pool(device->device(), 32ULL * 32ULL * 8ULL);

    {
        const auto lease = pool.acquire(desc);
        REQUIRE(lease);
    }
    desc.width = 32;
    desc.height = 32;
    {
        const auto lease = pool.acquire(desc);
        REQUIRE(lease);
    }

    desc.width = 16;
    desc.height = 16;
    {
        const auto lease = pool.acquire(desc);
        REQUIRE(lease);
        REQUIRE_FALSE(lease.reused());
    }
    REQUIRE(pool.stats().evicted >= 2);
}

TEST_CASE("Texture pool enforces format size and mip accounting", "[gpu][pool]") {
    const auto device = lunar::gpu::GpuDevice::create_headless();
    lunar::gpu::TexturePool pool(device->device(), 4096);

    lunar::gpu::TextureDesc unsupported;
    unsupported.format = WGPUTextureFormat_RGBA8Unorm;
    REQUIRE_FALSE(pool.acquire(unsupported));

    lunar::gpu::TextureDesc oversized;
    oversized.width = 64;
    oversized.height = 64;
    REQUIRE_FALSE(pool.acquire(oversized));

    lunar::gpu::TextureDesc mipmapped;
    mipmapped.width = 8;
    mipmapped.height = 8;
    mipmapped.mip_level_count = 3;
    mipmapped.format = WGPUTextureFormat_RGBA32Float;
    const auto lease = pool.acquire(mipmapped);
    REQUIRE(lease);
    REQUIRE(lease.bytes() == 8ULL * 8ULL * 16ULL + 4ULL * 4ULL * 16ULL + 2ULL * 2ULL * 16ULL);
}

TEST_CASE("Texture pool trim and clear release cached textures", "[gpu][pool]") {
    const auto device = lunar::gpu::GpuDevice::create_headless();
    lunar::gpu::TexturePool pool(device->device(), 1024 * 1024);
    lunar::gpu::TextureDesc desc;
    desc.width = 8;
    desc.height = 8;

    {
        const auto lease = pool.acquire(desc);
        REQUIRE(lease);
    }
    REQUIRE(pool.stats().cached == 1);
    pool.trim(0);
    REQUIRE(pool.stats().cached == 0);
    REQUIRE(pool.stats().total_bytes == 0);

    {
        const auto lease = pool.acquire(desc);
        REQUIRE(lease);
    }
    pool.clear();
    REQUIRE(pool.stats().cached == 0);
}

TEST_CASE("Texture pool creates the requested texture properties", "[gpu][pool]") {
    const auto device = lunar::gpu::GpuDevice::create_headless();
    lunar::gpu::TexturePool pool(device->device(), 1024 * 1024);

    lunar::gpu::TextureDesc desc;
    desc.width = 48;
    desc.height = 27;
    desc.mip_level_count = 2;
    desc.format = WGPUTextureFormat_RGBA32Float;
    desc.label = "properties";

    const auto lease = pool.acquire(desc);
    REQUIRE(lease);
    REQUIRE(wgpuTextureGetWidth(lease.get()) == 48);
    REQUIRE(wgpuTextureGetHeight(lease.get()) == 27);
    REQUIRE(wgpuTextureGetFormat(lease.get()) == WGPUTextureFormat_RGBA32Float);
    REQUIRE(wgpuTextureGetMipLevelCount(lease.get()) == 2);
    REQUIRE(wgpuTextureGetSampleCount(lease.get()) == 1);
    REQUIRE(wgpuTextureGetDimension(lease.get()) == WGPUTextureDimension_2D);
}

TEST_CASE("Texture pool trim ignores live leases", "[gpu][pool]") {
    const auto device = lunar::gpu::GpuDevice::create_headless();
    lunar::gpu::TexturePool pool(device->device(), 1024 * 1024);

    lunar::gpu::TextureDesc live_desc;
    live_desc.width = 16;
    live_desc.height = 16;
    const auto live = pool.acquire(live_desc);
    REQUIRE(live);

    {
        lunar::gpu::TextureDesc cached_desc;
        cached_desc.width = 32;
        cached_desc.height = 32;
        const auto cached = pool.acquire(cached_desc);
        REQUIRE(cached);
    }

    REQUIRE(pool.stats().cached == 1);
    REQUIRE(pool.stats().cached_bytes == 32ULL * 32ULL * 8ULL);
    pool.trim(0);
    REQUIRE(pool.stats().cached == 0);
    REQUIRE(pool.stats().cached_bytes == 0);
    REQUIRE(pool.stats().total_bytes == 16ULL * 16ULL * 8ULL);
    REQUIRE(live);
}

TEST_CASE("Texture pool supports concurrent leases", "[gpu][pool]") {
    const auto device = lunar::gpu::GpuDevice::create_headless();
    lunar::gpu::TexturePool pool(device->device(), 8ULL * 1024ULL * 1024ULL);
    std::vector<std::thread> threads;
    std::array<int, 8> results{};

    for (std::size_t index = 0; index < results.size(); ++index) {
        threads.emplace_back([&, index] {
            lunar::gpu::TextureDesc desc;
            desc.width = static_cast<std::uint32_t>(32 + index);
            desc.height = 32;
            const auto lease = pool.acquire(desc);
            results[index] = static_cast<bool>(lease);
        });
    }
    for (auto& thread : threads) {
        thread.join();
    }

    for (const bool result : results) {
        REQUIRE(result);
    }
    REQUIRE(pool.stats().created == results.size());
}
