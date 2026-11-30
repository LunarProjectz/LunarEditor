#include "lunar/gpu/texture_pool.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <iterator>
#include <list>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace lunar::gpu {

struct TextureHandle {
    WGPUTexture texture{nullptr};
    TextureDesc desc{};
    std::uint64_t bytes{0};
};

namespace {

struct TextureKey {
    std::uint32_t width{0};
    std::uint32_t height{0};
    std::uint32_t mip_level_count{1};
    std::uint32_t sample_count{1};
    WGPUTextureFormat format{WGPUTextureFormat_RGBA16Float};
    WGPUTextureUsage usage{0};

    [[nodiscard]] friend constexpr bool operator==(const TextureKey&, const TextureKey&) = default;
};

[[nodiscard]] TextureKey key_of(const TextureDesc& desc) noexcept {
    return TextureKey{
        desc.width,
        desc.height,
        desc.mip_level_count,
        desc.sample_count,
        desc.format,
        desc.usage,
    };
}

struct TextureKeyHash {
    [[nodiscard]] std::size_t operator()(const TextureKey& key) const noexcept {
        std::size_t hash = key.width;
        const auto combine = [&hash](std::uint64_t value) {
            hash ^= static_cast<std::size_t>(value) + 0x9e3779b97f4a7c15ULL + (hash << 6) + (hash >> 2);
        };
        combine(key.height);
        combine(key.mip_level_count);
        combine(key.sample_count);
        combine(static_cast<std::uint64_t>(key.format));
        combine(static_cast<std::uint64_t>(key.usage));
        return hash;
    }
};

struct CachedTexture {
    WGPUTexture texture{nullptr};
    TextureKey key{};
    std::uint64_t bytes{0};
};

[[nodiscard]] std::uint64_t texture_bytes(const TextureDesc& desc) noexcept {
    const std::uint64_t block_bytes =
        desc.format == WGPUTextureFormat_RGBA16Float ? 8ULL
        : desc.format == WGPUTextureFormat_RGBA32Float ? 16ULL
        : 0ULL;
    if (block_bytes == 0) {
        return 0;
    }

    std::uint64_t total = 0;
    for (std::uint32_t level = 0; level < desc.mip_level_count; ++level) {
        const std::uint64_t width = std::max<std::uint64_t>(1ULL, desc.width >> level);
        const std::uint64_t height = std::max<std::uint64_t>(1ULL, desc.height >> level);
        if (width > UINT64_MAX / height || width * height > UINT64_MAX / block_bytes) {
            return 0;
        }
        const std::uint64_t level_bytes = width * height * block_bytes;
        if (level_bytes > UINT64_MAX - total) {
            return 0;
        }
        total += level_bytes;
    }
    return total;
}

[[nodiscard]] bool valid_desc(const TextureDesc& desc) noexcept {
    return desc.width > 0
        && desc.height > 0
        && desc.mip_level_count > 0
        && desc.mip_level_count <= static_cast<std::uint32_t>(
            std::bit_width(std::max(desc.width, desc.height)))
        && desc.sample_count == 1
        && (desc.format == WGPUTextureFormat_RGBA16Float
            || desc.format == WGPUTextureFormat_RGBA32Float);
}

} // namespace

struct PoolState {
    WGPUDevice device{nullptr};
    std::uint64_t max_bytes{0};
    mutable std::mutex mutex;
    std::list<CachedTexture> lru; // front = most recently released
    std::unordered_multimap<TextureKey, std::list<CachedTexture>::iterator, TextureKeyHash> index;
    TexturePoolStats stats;
    std::uint64_t total_bytes{0};
    std::uint64_t cached_bytes{0};
    std::mutex generation_mutex;
    std::uint64_t generation{0};

    ~PoolState() {
        for (auto& entry : lru) {
            if (entry.texture != nullptr) {
                wgpuTextureRelease(entry.texture);
            }
        }
    }

    void destroy_cached(std::list<CachedTexture>::iterator entry) noexcept {
        if (entry->texture != nullptr) {
            wgpuTextureRelease(entry->texture);
        }
        total_bytes -= entry->bytes;
        cached_bytes -= entry->bytes;
        ++stats.evicted;
        --stats.cached;
        const auto [first, last] = index.equal_range(entry->key);
        const auto found = std::find_if(first, last, [entry](const auto& indexed) {
            return indexed.second == entry;
        });
        index.erase(found);
        lru.erase(entry);
    }

    void evict_until_fit(std::uint64_t incoming_bytes) noexcept {
        while (!lru.empty()
            && (total_bytes > max_bytes || incoming_bytes > max_bytes - total_bytes)) {
            destroy_cached(std::prev(lru.end()));
        }
    }

    void release(
        WGPUTexture texture,
        const TextureDesc& desc,
        std::uint64_t bytes,
        std::uint64_t handle_generation) noexcept {
        std::lock_guard lock(mutex);
        if (stats.leased > 0) {
            --stats.leased;
        }
        {
            std::lock_guard generation_lock(generation_mutex);
            if (handle_generation != generation) {
                wgpuTextureRelease(texture);
                total_bytes -= bytes;
                ++stats.evicted;
                return;
            }
        }

        if (bytes <= max_bytes && total_bytes <= max_bytes) {
            const TextureKey key = key_of(desc);
            try {
                lru.push_front(CachedTexture{texture, key, bytes});
                try {
                    index.emplace(key, lru.begin());
                } catch (...) {
                    lru.pop_front();
                    throw;
                }
                cached_bytes += bytes;
                ++stats.cached;
                return;
            } catch (...) {
                // Returning a lease may run in a destructor. Free it if the
                // cache cannot allocate bookkeeping for this texture.
            }
        }

        wgpuTextureRelease(texture);
        total_bytes -= bytes;
        ++stats.evicted;
    }
};

WGPUTexture TextureLease::get() const noexcept {
    return handle_ != nullptr ? handle_->texture : nullptr;
}

const TextureDesc& TextureLease::desc() const noexcept {
    return desc_;
}

std::uint64_t TextureLease::bytes() const noexcept {
    return handle_ != nullptr ? handle_->bytes : 0;
}

bool TextureLease::reused() const noexcept {
    return reused_;
}

TextureLease::operator bool() const noexcept {
    return handle_ != nullptr && handle_->texture != nullptr;
}

TextureLease::TextureLease(
    std::shared_ptr<TextureHandle> handle,
    TextureDesc desc,
    bool reused)
    : handle_(std::move(handle)), desc_(desc), reused_(reused) {}

TexturePool::TexturePool(WGPUDevice device, std::uint64_t max_bytes)
    : state_(std::make_shared<PoolState>()), max_bytes_(max_bytes) {
    state_->device = device;
    state_->max_bytes = max_bytes;
}

TextureLease TexturePool::acquire(const TextureDesc& desc) {
    if (state_ == nullptr || state_->device == nullptr || !valid_desc(desc)) {
        return {};
    }
    const std::uint64_t bytes = texture_bytes(desc);
    if (bytes == 0 || bytes > state_->max_bytes) {
        return {};
    }

    std::lock_guard lock(state_->mutex);
    const TextureKey key = key_of(desc);
    if (const auto found = state_->index.find(key); found != state_->index.end()) {
        auto entry = found->second;
        WGPUTexture texture = entry->texture;
        state_->index.erase(found);
        state_->lru.erase(entry);
        state_->cached_bytes -= bytes;
        --state_->stats.cached;
        ++state_->stats.reused;
        ++state_->stats.leased;

        std::uint64_t generation = 0;
        {
            std::lock_guard generation_lock(state_->generation_mutex);
            generation = state_->generation;
        }
        const std::weak_ptr<PoolState> weak = state_;
        const auto deleter = [weak, desc, bytes, generation](TextureHandle* handle) {
            if (const auto pool = weak.lock(); pool != nullptr && handle->texture != nullptr) {
                pool->release(handle->texture, desc, bytes, generation);
            } else if (handle->texture != nullptr) {
                wgpuTextureRelease(handle->texture);
            }
            delete handle;
        };
        auto handle = std::shared_ptr<TextureHandle>(
            new TextureHandle{texture, desc, bytes},
            deleter);
        return TextureLease(std::move(handle), desc, true);
    }

    state_->evict_until_fit(bytes);
    if (state_->total_bytes > state_->max_bytes
        || bytes > state_->max_bytes - state_->total_bytes) {
        return {};
    }

    const WGPUTextureDescriptor descriptor{
        nullptr,
        WGPUStringView{desc.label, WGPU_STRLEN},
        desc.usage,
        WGPUTextureDimension_2D,
        WGPUExtent3D{desc.width, desc.height, 1},
        desc.format,
        desc.mip_level_count,
        desc.sample_count,
        0,
        nullptr,
    };
    WGPUTexture texture = wgpuDeviceCreateTexture(state_->device, &descriptor);
    if (texture == nullptr) {
        return {};
    }

    state_->total_bytes += bytes;
    state_->stats.peak_bytes = std::max(state_->stats.peak_bytes, state_->total_bytes);
    ++state_->stats.created;
    ++state_->stats.leased;

    std::uint64_t generation = 0;
    {
        std::lock_guard generation_lock(state_->generation_mutex);
        generation = state_->generation;
    }
    const std::weak_ptr<PoolState> weak = state_;
    const auto deleter = [weak, desc, bytes, generation](TextureHandle* handle) {
        if (const auto pool = weak.lock(); pool != nullptr && handle->texture != nullptr) {
            pool->release(handle->texture, desc, bytes, generation);
        } else if (handle->texture != nullptr) {
            wgpuTextureRelease(handle->texture);
        }
        delete handle;
    };
    auto handle = std::shared_ptr<TextureHandle>(
        new TextureHandle{texture, desc, bytes},
        deleter);
    return TextureLease(std::move(handle), desc, false);
}

void TexturePool::clear() noexcept {
    if (state_ == nullptr) {
        return;
    }
    std::lock_guard lock(state_->mutex);
    {
        std::lock_guard generation_lock(state_->generation_mutex);
        ++state_->generation;
    }
    while (!state_->lru.empty()) {
        state_->destroy_cached(std::prev(state_->lru.end()));
    }
}

void TexturePool::trim(std::uint64_t keep_bytes) noexcept {
    if (state_ == nullptr) {
        return;
    }
    std::lock_guard lock(state_->mutex);
    while (state_->cached_bytes > keep_bytes && !state_->lru.empty()) {
        state_->destroy_cached(std::prev(state_->lru.end()));
    }
}

TexturePoolStats TexturePool::stats() const {
    if (state_ == nullptr) {
        return {};
    }
    std::lock_guard lock(state_->mutex);
    TexturePoolStats result = state_->stats;
    result.total_bytes = state_->total_bytes;
    result.cached_bytes = state_->cached_bytes;
    return result;
}

std::uint64_t TexturePool::max_bytes() const noexcept {
    return max_bytes_;
}

bool TexturePool::valid() const noexcept {
    return state_ != nullptr && state_->device != nullptr;
}

} // namespace lunar::gpu
