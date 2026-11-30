#pragma once

#include <cstdint>
#include <memory>
#include <mutex>

#include <webgpu/webgpu.h>

namespace lunar::gpu {

struct TextureDesc {
    std::uint32_t width{1};
    std::uint32_t height{1};
    std::uint32_t mip_level_count{1};
    std::uint32_t sample_count{1};
    WGPUTextureFormat format{WGPUTextureFormat_RGBA16Float};
    const char* label{nullptr};
    WGPUTextureUsage usage{
        WGPUTextureUsage_TextureBinding
        | WGPUTextureUsage_CopySrc
        | WGPUTextureUsage_CopyDst
        | WGPUTextureUsage_RenderAttachment};

    /// Label is diagnostic only and does not participate in equality.
    [[nodiscard]] friend constexpr bool operator==(const TextureDesc& lhs, const TextureDesc& rhs) {
        return lhs.width == rhs.width
            && lhs.height == rhs.height
            && lhs.mip_level_count == rhs.mip_level_count
            && lhs.sample_count == rhs.sample_count
            && lhs.format == rhs.format
            && lhs.usage == rhs.usage;
    }
};

struct TexturePoolStats {
    std::uint64_t created{0};
    std::uint64_t reused{0};
    std::uint64_t evicted{0};
    std::uint64_t leased{0};
    std::uint64_t cached{0};
    std::uint64_t total_bytes{0};
    std::uint64_t cached_bytes{0};
    std::uint64_t peak_bytes{0};
};

struct PoolState;
struct TextureHandle;

/// Releasable GPU texture. When the lease is destroyed the texture returns to
/// its pool's free LRU or is released if over budget.
class TextureLease {
public:
    TextureLease() = default;
    TextureLease(TextureLease&&) noexcept = default;
    TextureLease& operator=(TextureLease&&) noexcept = default;
    TextureLease(const TextureLease&) = delete;
    TextureLease& operator=(const TextureLease&) = delete;
    ~TextureLease() = default;

    [[nodiscard]] WGPUTexture get() const noexcept;
    [[nodiscard]] const TextureDesc& desc() const noexcept;
    [[nodiscard]] std::uint64_t bytes() const noexcept;
    [[nodiscard]] bool reused() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    friend class TexturePool;
    TextureLease(std::shared_ptr<TextureHandle> handle, TextureDesc desc, bool reused);

    std::shared_ptr<TextureHandle> handle_;
    TextureDesc desc_{};
    bool reused_{false};
};

/// Thread-safe LRU pool for linear float render targets. The supplied WGPUDevice
/// and its queue must outlive the pool and every lease.
class TexturePool {
public:
    explicit TexturePool(
        WGPUDevice device = nullptr,
        std::uint64_t max_bytes = 512ULL * 1024ULL * 1024ULL);
    TexturePool(TexturePool&&) noexcept = default;
    TexturePool& operator=(TexturePool&&) noexcept = default;
    TexturePool(const TexturePool&) = delete;
    TexturePool& operator=(const TexturePool&) = delete;
    ~TexturePool() = default;

    /// Returns an empty lease for an invalid/unsupported description or when
    /// the texture cannot fit within the byte budget after LRU eviction.
    [[nodiscard]] TextureLease acquire(const TextureDesc& desc);

    /// Releases every cached (non-leased) texture.
    void clear() noexcept;

    /// Evicts cached textures until the cache holds at most `keep_bytes`.
    void trim(std::uint64_t keep_bytes) noexcept;

    [[nodiscard]] TexturePoolStats stats() const;
    [[nodiscard]] std::uint64_t max_bytes() const noexcept;
    [[nodiscard]] bool valid() const noexcept;

private:
    std::shared_ptr<PoolState> state_;
    std::uint64_t max_bytes_{0};
};

} // namespace lunar::gpu
