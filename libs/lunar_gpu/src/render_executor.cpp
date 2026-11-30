#include "lunar/gpu/render_executor.hpp"

#include "lunar/gpu/device.hpp"
#include "lunar/gpu/shader_module.hpp"
#include "lunar/gpu/texture_pool.hpp"

#include <glm/mat4x4.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <list>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace lunar::gpu {
namespace {

constexpr std::uint64_t kReadbackTimeoutNs = 60ULL * 1'000'000'000ULL;
constexpr std::uint32_t kMaskFlagInverted = 1U << 1U;

enum class ShaderId : std::size_t {
    Solid = 0,
    Transform,
    Mask,
    Blend,
    Display,
    FusedPixelOps,
    ComputeEffects,
};

enum class LayoutId : std::size_t {
    Solid = 0,
    SingleTexture,
    Mask,
    Blend,
};

[[nodiscard]] WGPUStringView sv(const char* text) noexcept {
    return WGPUStringView{text, WGPU_STRLEN};
}

[[nodiscard]] WGPUTextureFormat texture_format(Precision precision) noexcept {
    return precision == Precision::Full
        ? WGPUTextureFormat_RGBA32Float
        : WGPUTextureFormat_RGBA16Float;
}

[[nodiscard]] std::uint32_t bytes_per_pixel(Precision precision) noexcept {
    return precision == Precision::Full ? 16U : 8U;
}

[[nodiscard]] float half_to_float(std::uint16_t value) noexcept {
    const std::uint32_t sign = (value >> 15U) & 1U;
    std::uint32_t exponent = (value >> 10U) & 0x1FU;
    std::uint32_t mantissa = value & 0x3FFU;
    std::uint32_t bits = 0;

    if (exponent == 0) {
        if (mantissa == 0) {
            bits = sign << 31U;
        } else {
            exponent = 127U - 15U + 1U;
            while ((mantissa & 0x400U) == 0) {
                mantissa <<= 1U;
                --exponent;
            }
            mantissa &= 0x3FFU;
            bits = (sign << 31U) | (exponent << 23U) | (mantissa << 13U);
        }
    } else if (exponent == 31U) {
        bits = (sign << 31U) | 0x7F800000U | (mantissa << 13U);
    } else {
        bits = (sign << 31U) | ((exponent - 15U + 127U) << 23U) | (mantissa << 13U);
    }

    float result = 0.0F;
    std::memcpy(&result, &bits, sizeof(result));
    return result;
}

[[nodiscard]] WGPUTextureView create_view(WGPUTexture texture, const char* label) {
    WGPUTextureViewDescriptor descriptor = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
    descriptor.label = sv(label);
    descriptor.format = wgpuTextureGetFormat(texture);
    descriptor.dimension = WGPUTextureViewDimension_2D;
    descriptor.baseMipLevel = 0;
    descriptor.mipLevelCount = 1;
    descriptor.baseArrayLayer = 0;
    descriptor.arrayLayerCount = 1;
    descriptor.aspect = WGPUTextureAspect_All;
    return wgpuTextureCreateView(texture, &descriptor);
}

struct MaskUniforms {
    float width;
    float height;
    std::uint32_t mask_count;
    std::uint32_t subdivisions;
};
static_assert(sizeof(MaskUniforms) == 16);

struct BlendUniforms {
    std::uint32_t blend_mode;
    std::uint32_t matte_mode;
    float opacity;
    float matte_opacity;
};
static_assert(sizeof(BlendUniforms) == 16);

struct GpuMask {
    std::uint32_t segment_offset;
    std::uint32_t segment_count;
    std::uint32_t flags;
    std::uint32_t pad0;
    float feather;
    float expansion;
    float opacity;
    float pad1;
    float bbox_min_x;
    float bbox_min_y;
    float bbox_max_x;
    float bbox_max_y;
    float pad2[4];
};
static_assert(sizeof(GpuMask) == 64);

struct GpuSegment {
    float p0[2];
    float p1[2];
    float p2[2];
    float p3[2];
};
static_assert(sizeof(GpuSegment) == 32);

struct FusedUniforms {
    std::uint32_t op_count{0};
    std::uint32_t has_transform{0};
    float width{0.0F};
    float height{0.0F};
    glm::mat4 inverse_transform{1.0F};
    std::array<std::array<std::uint32_t, 4>, 8> kinds{};
    std::array<std::array<float, 4>, 256> params{};
    std::array<std::array<float, 4>, 2048> curve_lut{};
};
static_assert(sizeof(FusedUniforms) == 37072);

struct FusedBindGroups {
    WGPUBindGroup input{nullptr};
    WGPUBindGroup params{nullptr};
};

struct ComputeUniforms {
    std::uint32_t width{0};
    std::uint32_t height{0};
    std::uint32_t pass{0};
    std::uint32_t pad{0};
    std::array<std::array<float, 4>, 8> values{};
};
static_assert(sizeof(ComputeUniforms) == 144);

enum class ComputeEffect : std::size_t {
    DeepGlow = 0,
    BlurMoCurves = 1,
    EdgeRays = 2,
    UnsharpMask = 3,
    TurbulentDisplace = 4,
    RippleDissolve = 5,
    DropShadow = 6,
    BevelAlpha = 7,
    StylizeLed = 8,
    StylizeJpeg = 9,
    StylizeFolded = 10,
    Count = 11,
};

[[nodiscard]] std::optional<ComputeEffect> classify_compute(std::string_view name) noexcept {
    if (name == "fx.deep_glow" || name == "PEDG" || name == "PEDG2" || name == "ADBE Glo2") {
        return ComputeEffect::DeepGlow;
    }
    if (name == "fx.blur_mocurves" || name == "S_BlurMoCurves") {
        return ComputeEffect::BlurMoCurves;
    }
    if (name == "fx.edge_rays" || name == "S_EdgeRays") {
        return ComputeEffect::EdgeRays;
    }
    if (name == "fx.unsharp_mask" || name == "ADBE Sharpen" || name == "ADBE Unsharp Mask2") {
        return ComputeEffect::UnsharpMask;
    }
    if (name == "fx.uv_displace" || name == "ADBE Turbulent Displace") {
        return ComputeEffect::TurbulentDisplace;
    }
    if (name == "fx.ripple_dissolve" || name == "BCC Ripple Dissolve") {
        return ComputeEffect::RippleDissolve;
    }
    if (name == "fx.drop_shadow" || name == "ADBE Drop Shadow" || name == "S_DropShadow") {
        return ComputeEffect::DropShadow;
    }
    if (name == "fx.bevel_alpha" || name == "ADBE Bevel Alpha") {
        return ComputeEffect::BevelAlpha;
    }
    if (name == "fx.stylize_led" || name == "BCC4LED") {
        return ComputeEffect::StylizeLed;
    }
    if (name == "fx.stylize_jpeg" || name == "S_JpegDamage") {
        return ComputeEffect::StylizeJpeg;
    }
    if (name == "fx.stylize_folded" || name == "S_TextureFolded") {
        return ComputeEffect::StylizeFolded;
    }
    return std::nullopt;
}

[[nodiscard]] const char* compute_entry_name(ComputeEffect effect) noexcept {
    switch (effect) {
    case ComputeEffect::DeepGlow:
        return "deep_glow_main";
    case ComputeEffect::BlurMoCurves:
        return "blur_mocurves_main";
    case ComputeEffect::EdgeRays:
        return "edge_rays_main";
    case ComputeEffect::UnsharpMask:
        return "unsharp_mask_main";
    case ComputeEffect::TurbulentDisplace:
        return "turbulent_displace_main";
    case ComputeEffect::RippleDissolve:
        return "ripple_dissolve_main";
    case ComputeEffect::DropShadow:
        return "drop_shadow_main";
    case ComputeEffect::BevelAlpha:
        return "bevel_alpha_main";
    case ComputeEffect::StylizeLed:
        return "stylize_led_main";
    case ComputeEffect::StylizeJpeg:
        return "stylize_jpeg_main";
    case ComputeEffect::StylizeFolded:
        return "stylize_folded_main";
    case ComputeEffect::Count:
        break;
    }
    return "";
}

[[nodiscard]] std::uint32_t compute_pass_count(ComputeEffect effect) noexcept {
    switch (effect) {
    case ComputeEffect::DeepGlow:
        return 4;
    case ComputeEffect::DropShadow:
        return 4;
    case ComputeEffect::UnsharpMask:
        return 3;
    default:
        return 1;
    }
}

struct MapState {
    bool done{false};
    bool ok{false};
};

void on_buffer_mapped(
    WGPUMapAsyncStatus status,
    WGPUStringView /*message*/,
    void* userdata1,
    void* /*userdata2*/) {
    auto* state = static_cast<MapState*>(userdata1);
    state->done = true;
    state->ok = status == WGPUMapAsyncStatus_Success;
}

struct FrameResources {
    std::vector<TextureLease> textures;
    std::vector<WGPUTextureView> views;
    std::vector<WGPUBuffer> buffers;
    std::vector<WGPUBindGroup> bind_groups;

    ~FrameResources() {
        for (const WGPUBindGroup bind_group : bind_groups) {
            if (bind_group != nullptr) {
                wgpuBindGroupRelease(bind_group);
            }
        }
        for (const WGPUTextureView view : views) {
            if (view != nullptr) {
                wgpuTextureViewRelease(view);
            }
        }
        for (const WGPUBuffer buffer : buffers) {
            if (buffer != nullptr) {
                wgpuBufferRelease(buffer);
            }
        }
    }
};

struct PresentationTarget {
    WGPUTextureView texture;
    WGPUTextureFormat format;
    ViewportExtent surface;
    ViewportExtent composition;
    ViewportView view;
};

struct PresentationUniforms {
    float x;
    float y;
    float width;
    float height;
    float tile;
    std::uint32_t channels;
    std::uint32_t checkerboard;
    std::uint32_t padding{0};
};
static_assert(sizeof(PresentationUniforms) == 32);

} // namespace

struct RenderExecutor::Impl {
    GpuDevice* device{nullptr};
    TexturePool* textures{nullptr};
    std::filesystem::path shader_directory;
    std::array<std::unique_ptr<ShaderModule>, 7> shaders{};
    std::array<WGPUBindGroupLayout, 4> bind_group_layouts{};
    std::array<WGPUPipelineLayout, 4> pipeline_layouts{};
    std::array<std::array<WGPURenderPipeline, 2>, 5> pipelines{};
    WGPUBindGroupLayout fused_input_layout{nullptr};
    WGPUBindGroupLayout fused_params_layout{nullptr};
    WGPUPipelineLayout fused_pipeline_layout{nullptr};
    std::array<WGPURenderPipeline, 2> fused_pipelines{};
    WGPUBindGroupLayout compute_input_layout{nullptr};
    WGPUBindGroupLayout compute_params_layout{nullptr};
    WGPUPipelineLayout compute_pipeline_layout{nullptr};
    std::array<WGPUComputePipeline, static_cast<std::size_t>(ComputeEffect::Count)> compute_pipelines{};
    std::unique_ptr<ShaderModule> presentation_shader;
    WGPURenderPipeline presentation_pipeline{nullptr};
    WGPUTextureFormat presentation_format{WGPUTextureFormat_Undefined};
    TextureLease dummy_texture{};
    WGPUTextureView dummy_view{nullptr};
    struct CachedNode {
        CacheKey key;
        TextureLease target;
    };
    std::list<CachedNode> node_cache;
    std::unordered_map<CacheKey, std::list<CachedNode>::iterator> cache_index;
    std::uint64_t cached_bytes{0};
    RenderExecutionStats last_stats;

    void evict_cached_node() {
        auto entry = std::prev(node_cache.end());
        cached_bytes -= entry->target.bytes();
        cache_index.erase(entry->key);
        node_cache.erase(entry);
    }

    [[nodiscard]] TextureLease take_cached_node(CacheKey key, const TextureDesc& desc) {
        const auto found = cache_index.find(key);
        if (found == cache_index.end() || found->second->target.desc() != desc) {
            return {};
        }
        const auto entry = found->second;
        TextureLease target = std::move(entry->target);
        cached_bytes -= target.bytes();
        node_cache.erase(entry);
        cache_index.erase(found);
        return target;
    }

    void cache_node(CacheKey key, TextureLease target) {
        // Keep working room for scratch textures and simultaneously live nodes.
        const auto budget = textures->max_bytes() / 4;
        if (key == 0 || target.bytes() > budget || cache_index.contains(key)) {
            return;
        }
        while (cached_bytes > budget - target.bytes()) {
            evict_cached_node();
        }
        node_cache.push_front({key, std::move(target)});
        try {
            cache_index.emplace(key, node_cache.begin());
        } catch (...) {
            node_cache.pop_front();
            throw;
        }
        cached_bytes += node_cache.front().target.bytes();
    }

    [[nodiscard]] TextureLease acquire_target(const TextureDesc& desc) {
        TextureLease target = textures->acquire(desc);
        while (!target && !node_cache.empty()) {
            evict_cached_node();
            target = textures->acquire(desc);
        }
        return target;
    }

    void release_pipelines() noexcept {
        if (presentation_pipeline != nullptr) {
            wgpuRenderPipelineRelease(presentation_pipeline);
            presentation_pipeline = nullptr;
        }
        for (WGPUComputePipeline& pipeline : compute_pipelines) {
            if (pipeline != nullptr) {
                wgpuComputePipelineRelease(pipeline);
                pipeline = nullptr;
            }
        }
        for (WGPURenderPipeline& pipeline : fused_pipelines) {
            if (pipeline != nullptr) {
                wgpuRenderPipelineRelease(pipeline);
                pipeline = nullptr;
            }
        }
        for (auto& entry : pipelines) {
            for (WGPURenderPipeline& pipeline : entry) {
                if (pipeline != nullptr) {
                    wgpuRenderPipelineRelease(pipeline);
                    pipeline = nullptr;
                }
            }
        }
    }

    ~Impl() {
        release_pipelines();
        if (compute_pipeline_layout != nullptr) {
            wgpuPipelineLayoutRelease(compute_pipeline_layout);
            compute_pipeline_layout = nullptr;
        }
        if (compute_params_layout != nullptr) {
            wgpuBindGroupLayoutRelease(compute_params_layout);
            compute_params_layout = nullptr;
        }
        if (compute_input_layout != nullptr) {
            wgpuBindGroupLayoutRelease(compute_input_layout);
            compute_input_layout = nullptr;
        }
        if (fused_pipeline_layout != nullptr) {
            wgpuPipelineLayoutRelease(fused_pipeline_layout);
            fused_pipeline_layout = nullptr;
        }
        if (fused_params_layout != nullptr) {
            wgpuBindGroupLayoutRelease(fused_params_layout);
            fused_params_layout = nullptr;
        }
        if (fused_input_layout != nullptr) {
            wgpuBindGroupLayoutRelease(fused_input_layout);
            fused_input_layout = nullptr;
        }
        for (WGPUPipelineLayout& layout : pipeline_layouts) {
            if (layout != nullptr) {
                wgpuPipelineLayoutRelease(layout);
                layout = nullptr;
            }
        }
        for (WGPUBindGroupLayout& layout : bind_group_layouts) {
            if (layout != nullptr) {
                wgpuBindGroupLayoutRelease(layout);
                layout = nullptr;
            }
        }
        if (sampler_ != nullptr) {
            wgpuSamplerRelease(sampler_);
            sampler_ = nullptr;
        }
        if (dummy_view != nullptr) {
            wgpuTextureViewRelease(dummy_view);
            dummy_view = nullptr;
        }
    }

    [[nodiscard]] WGPUBindGroupLayout create_bind_group_layout(
        std::vector<WGPUBindGroupLayoutEntry> entries) {
        WGPUBindGroupLayoutDescriptor descriptor = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        descriptor.label = sv("lunar-bind-group-layout");
        descriptor.entryCount = entries.size();
        descriptor.entries = entries.data();
        WGPUBindGroupLayout layout = wgpuDeviceCreateBindGroupLayout(device->device(), &descriptor);
        if (layout == nullptr) {
            throw std::runtime_error("failed to create a Dawn bind group layout");
        }
        return layout;
    }

    [[nodiscard]] WGPUPipelineLayout create_pipeline_layout(WGPUBindGroupLayout bind_group_layout) {
        WGPUPipelineLayoutDescriptor descriptor = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
        descriptor.label = sv("lunar-pipeline-layout");
        descriptor.bindGroupLayoutCount = 1;
        descriptor.bindGroupLayouts = &bind_group_layout;
        descriptor.immediateSize = 0;
        WGPUPipelineLayout layout = wgpuDeviceCreatePipelineLayout(device->device(), &descriptor);
        if (layout == nullptr) {
            throw std::runtime_error("failed to create a Dawn pipeline layout");
        }
        return layout;
    }

    [[nodiscard]] static WGPUBindGroupLayoutEntry uniform_entry(std::uint32_t binding) {
        WGPUBindGroupLayoutEntry entry = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        entry.binding = binding;
        entry.visibility = WGPUShaderStage_Fragment;
        entry.buffer.type = WGPUBufferBindingType_Uniform;
        return entry;
    }

    [[nodiscard]] static WGPUBindGroupLayoutEntry storage_entry(std::uint32_t binding) {
        WGPUBindGroupLayoutEntry entry = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        entry.binding = binding;
        entry.visibility = WGPUShaderStage_Fragment;
        entry.buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
        return entry;
    }

    [[nodiscard]] static WGPUBindGroupLayoutEntry sampler_entry(std::uint32_t binding) {
        WGPUBindGroupLayoutEntry entry = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        entry.binding = binding;
        entry.visibility = WGPUShaderStage_Fragment;
        entry.sampler.type = WGPUSamplerBindingType_NonFiltering;
        return entry;
    }

    [[nodiscard]] static WGPUBindGroupLayoutEntry texture_entry(std::uint32_t binding) {
        WGPUBindGroupLayoutEntry entry = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        entry.binding = binding;
        entry.visibility = WGPUShaderStage_Fragment;
        entry.texture.sampleType = WGPUTextureSampleType_UnfilterableFloat;
        entry.texture.viewDimension = WGPUTextureViewDimension_2D;
        entry.texture.multisampled = WGPU_FALSE;
        return entry;
    }

    [[nodiscard]] static WGPUBindGroupLayoutEntry compute_texture_entry(std::uint32_t binding) {
        WGPUBindGroupLayoutEntry entry = texture_entry(binding);
        entry.visibility = WGPUShaderStage_Compute;
        return entry;
    }

    [[nodiscard]] static WGPUBindGroupLayoutEntry compute_sampler_entry(std::uint32_t binding) {
        WGPUBindGroupLayoutEntry entry = sampler_entry(binding);
        entry.visibility = WGPUShaderStage_Compute;
        return entry;
    }

    [[nodiscard]] static WGPUBindGroupLayoutEntry compute_uniform_entry(std::uint32_t binding) {
        WGPUBindGroupLayoutEntry entry = uniform_entry(binding);
        entry.visibility = WGPUShaderStage_Compute;
        return entry;
    }

    [[nodiscard]] static WGPUBindGroupLayoutEntry compute_storage_entry(std::uint32_t binding) {
        WGPUBindGroupLayoutEntry entry = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        entry.binding = binding;
        entry.visibility = WGPUShaderStage_Compute;
        entry.storageTexture.access = WGPUStorageTextureAccess_WriteOnly;
        entry.storageTexture.format = WGPUTextureFormat_RGBA16Float;
        entry.storageTexture.viewDimension = WGPUTextureViewDimension_2D;
        return entry;
    }

    void create_layouts() {
        bind_group_layouts[static_cast<std::size_t>(LayoutId::Solid)] =
            create_bind_group_layout({uniform_entry(0)});
        bind_group_layouts[static_cast<std::size_t>(LayoutId::SingleTexture)] =
            create_bind_group_layout({uniform_entry(0), sampler_entry(1), texture_entry(2)});
        bind_group_layouts[static_cast<std::size_t>(LayoutId::Mask)] =
            create_bind_group_layout({
                uniform_entry(0),
                storage_entry(1),
                storage_entry(2),
                sampler_entry(3),
                texture_entry(4),
            });
        bind_group_layouts[static_cast<std::size_t>(LayoutId::Blend)] =
            create_bind_group_layout({
                uniform_entry(0),
                sampler_entry(1),
                texture_entry(2),
                texture_entry(3),
                texture_entry(4),
            });

        for (std::size_t index = 0; index < pipeline_layouts.size(); ++index) {
            pipeline_layouts[index] = create_pipeline_layout(bind_group_layouts[index]);
        }

        fused_input_layout = create_bind_group_layout({texture_entry(0), sampler_entry(1)});
        fused_params_layout = create_bind_group_layout({uniform_entry(0)});
        WGPUBindGroupLayout fused_layouts[2] = {fused_input_layout, fused_params_layout};
        WGPUPipelineLayoutDescriptor fused_descriptor = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
        fused_descriptor.label = sv("lunar-fused-pipeline-layout");
        fused_descriptor.bindGroupLayoutCount = 2;
        fused_descriptor.bindGroupLayouts = fused_layouts;
        fused_descriptor.immediateSize = 0;
        fused_pipeline_layout = wgpuDeviceCreatePipelineLayout(device->device(), &fused_descriptor);
        if (fused_pipeline_layout == nullptr) {
            throw std::runtime_error("failed to create the fused pixel-op pipeline layout");
        }

        compute_input_layout = create_bind_group_layout({
            compute_texture_entry(0),
            compute_sampler_entry(1),
            compute_texture_entry(2),
            compute_storage_entry(3),
        });
        compute_params_layout = create_bind_group_layout({compute_uniform_entry(0)});
        WGPUBindGroupLayout compute_layouts[2] = {compute_input_layout, compute_params_layout};
        WGPUPipelineLayoutDescriptor compute_descriptor = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
        compute_descriptor.label = sv("lunar-compute-pipeline-layout");
        compute_descriptor.bindGroupLayoutCount = 2;
        compute_descriptor.bindGroupLayouts = compute_layouts;
        compute_descriptor.immediateSize = 0;
        compute_pipeline_layout = wgpuDeviceCreatePipelineLayout(device->device(), &compute_descriptor);
        if (compute_pipeline_layout == nullptr) {
            throw std::runtime_error("failed to create the compute pipeline layout");
        }
    }

    [[nodiscard]] LayoutId layout_for(ShaderId shader) const noexcept {
        switch (shader) {
        case ShaderId::Solid:
            return LayoutId::Solid;
        case ShaderId::Transform:
        case ShaderId::Display:
            return LayoutId::SingleTexture;
        case ShaderId::Mask:
            return LayoutId::Mask;
        case ShaderId::Blend:
            return LayoutId::Blend;
        case ShaderId::FusedPixelOps:
            return LayoutId::Solid;
        case ShaderId::ComputeEffects:
            return LayoutId::Solid;
        }
        return LayoutId::Solid;
    }

    [[nodiscard]] WGPURenderPipeline create_fullscreen_pipeline(
        WGPUShaderModule shader, WGPUPipelineLayout layout, WGPUTextureFormat format) {
        WGPUColorTargetState target = WGPU_COLOR_TARGET_STATE_INIT;
        target.format = format;

        WGPUFragmentState fragment = WGPU_FRAGMENT_STATE_INIT;
        fragment.module = shader;
        fragment.entryPoint = sv("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &target;

        WGPURenderPipelineDescriptor descriptor = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
        descriptor.label = sv("lunar-fullscreen-pipeline");
        descriptor.layout = layout;
        descriptor.vertex.module = shader;
        descriptor.vertex.entryPoint = sv("vs_main");
        descriptor.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        descriptor.multisample.count = 1;
        descriptor.fragment = &fragment;
        auto pipeline = wgpuDeviceCreateRenderPipeline(device->device(), &descriptor);
        if (pipeline == nullptr) {
            throw std::runtime_error("failed to create a Dawn fullscreen pipeline");
        }
        return pipeline;
    }

    [[nodiscard]] WGPURenderPipeline pipeline_for(ShaderId shader, Precision precision) {
        const auto shader_index = static_cast<std::size_t>(shader);
        const auto precision_index = static_cast<std::size_t>(precision);
        const bool fused = shader == ShaderId::FusedPixelOps;
        auto& pipeline = fused
            ? fused_pipelines[precision_index] : pipelines[shader_index][precision_index];
        if (pipeline == nullptr) {
            const auto layout = fused
                ? fused_pipeline_layout : pipeline_layouts[static_cast<std::size_t>(layout_for(shader))];
            pipeline = create_fullscreen_pipeline(shaders[shader_index]->get(), layout, texture_format(precision));
        }
        return pipeline;
    }

    [[nodiscard]] WGPUComputePipeline compute_pipeline_for(ComputeEffect effect) {
        const auto index = static_cast<std::size_t>(effect);
        WGPUComputePipeline& pipeline = compute_pipelines[index];
        if (pipeline != nullptr) {
            return pipeline;
        }
        WGPUComputePipelineDescriptor descriptor = WGPU_COMPUTE_PIPELINE_DESCRIPTOR_INIT;
        descriptor.label = sv("lunar-compute-pipeline");
        descriptor.layout = compute_pipeline_layout;
        descriptor.compute.module = shaders[static_cast<std::size_t>(ShaderId::ComputeEffects)]->get();
        descriptor.compute.entryPoint = sv(compute_entry_name(effect));
        pipeline = wgpuDeviceCreateComputePipeline(device->device(), &descriptor);
        if (pipeline == nullptr) {
            throw std::runtime_error("failed to create a Dawn compute pipeline");
        }
        return pipeline;
    }

    [[nodiscard]] WGPUBuffer create_buffer(
        const void* data,
        std::size_t size,
        WGPUBufferUsage usage,
        FrameResources& resources) {
        WGPUBufferDescriptor descriptor = WGPU_BUFFER_DESCRIPTOR_INIT;
        descriptor.label = sv("lunar-pass-buffer");
        descriptor.usage = usage;
        descriptor.size = size;
        descriptor.mappedAtCreation = WGPU_FALSE;
        WGPUBuffer buffer = wgpuDeviceCreateBuffer(device->device(), &descriptor);
        if (buffer == nullptr) {
            throw std::runtime_error("failed to create a Dawn buffer");
        }
        resources.buffers.push_back(buffer);
        if (data != nullptr && size != 0) {
            wgpuQueueWriteBuffer(device->queue(), buffer, 0, data, size);
        }
        return buffer;
    }

    [[nodiscard]] WGPUBuffer uniform_buffer(
        const void* data,
        std::size_t size,
        FrameResources& resources) {
        return create_buffer(
            data,
            size,
            WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst,
            resources);
    }

    [[nodiscard]] WGPUBuffer storage_buffer(
        const void* data,
        std::size_t size,
        FrameResources& resources) {
        return create_buffer(
            data,
            size,
            WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst,
            resources);
    }

    [[nodiscard]] WGPUBindGroup create_bind_group_with_layout(
        WGPUBindGroupLayout layout,
        const std::vector<WGPUBindGroupEntry>& entries,
        FrameResources& resources) {
        WGPUBindGroupDescriptor descriptor = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        descriptor.label = sv("lunar-bind-group");
        descriptor.layout = layout;
        descriptor.entryCount = entries.size();
        descriptor.entries = entries.data();
        WGPUBindGroup bind_group = wgpuDeviceCreateBindGroup(device->device(), &descriptor);
        if (bind_group == nullptr) {
            throw std::runtime_error("failed to create a Dawn bind group");
        }
        resources.bind_groups.push_back(bind_group);
        return bind_group;
    }

    [[nodiscard]] WGPUBindGroup create_bind_group(
        LayoutId layout,
        const std::vector<WGPUBindGroupEntry>& entries,
        FrameResources& resources) {
        return create_bind_group_with_layout(
            bind_group_layouts[static_cast<std::size_t>(layout)],
            entries,
            resources);
    }

    [[nodiscard]] WGPUBindGroupEntry buffer_entry(
        std::uint32_t binding,
        WGPUBuffer buffer,
        std::uint64_t size) {
        WGPUBindGroupEntry entry = WGPU_BIND_GROUP_ENTRY_INIT;
        entry.binding = binding;
        entry.buffer = buffer;
        entry.offset = 0;
        entry.size = size;
        return entry;
    }

    [[nodiscard]] WGPUBindGroupEntry texture_entry_binding(
        std::uint32_t binding,
        WGPUTextureView view) {
        WGPUBindGroupEntry entry = WGPU_BIND_GROUP_ENTRY_INIT;
        entry.binding = binding;
        entry.textureView = view;
        return entry;
    }

    void encode_pass(
        WGPUCommandEncoder encoder,
        WGPUTextureView output,
        WGPURenderPipeline pipeline,
        WGPUBindGroup bind_group,
        WGPUBindGroup second_bind_group = nullptr) {
        WGPURenderPassColorAttachment attachment = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        attachment.view = output;
        attachment.resolveTarget = nullptr;
        attachment.loadOp = WGPULoadOp_Clear;
        attachment.storeOp = WGPUStoreOp_Store;
        attachment.clearValue = WGPUColor{0.0, 0.0, 0.0, 0.0};

        WGPURenderPassDescriptor descriptor = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        descriptor.label = sv("lunar-pass");
        descriptor.colorAttachmentCount = 1;
        descriptor.colorAttachments = &attachment;
        descriptor.depthStencilAttachment = nullptr;

        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &descriptor);
        if (pass == nullptr) {
            throw std::runtime_error("failed to begin a Dawn render pass");
        }
        wgpuRenderPassEncoderSetPipeline(pass, pipeline);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bind_group, 0, nullptr);
        if (second_bind_group != nullptr) {
            wgpuRenderPassEncoderSetBindGroup(pass, 1, second_bind_group, 0, nullptr);
        }
        wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);
    }

    [[nodiscard]] WGPUTextureView input_view(
        const RenderGraph& graph,
        const RenderNode& node,
        std::size_t slot,
        const std::vector<WGPUTextureView>& node_views) const {
        if (slot >= node.inputs.size()) {
            return dummy_view;
        }
        const NodeIndex input = node.inputs[slot];
        if (input == kInvalidNode) {
            return dummy_view;
        }
        if (input >= graph.nodes.size() || node_views[input] == nullptr) {
            throw std::runtime_error("render graph input is not a rendered node");
        }
        return node_views[input];
    }

    [[nodiscard]] WGPUBindGroup draw_solid(
        const RenderNode& node,
        FrameResources& resources) {
        const float color[4] = {
            static_cast<float>(node.color.r),
            static_cast<float>(node.color.g),
            static_cast<float>(node.color.b),
            static_cast<float>(node.color.a),
        };
        WGPUBuffer buffer = uniform_buffer(color, sizeof(color), resources);
        return create_bind_group(
            LayoutId::Solid,
            {buffer_entry(0, buffer, sizeof(color))},
            resources);
    }

    [[nodiscard]] WGPUBindGroup draw_single_texture(
        const RenderGraph& graph,
        const RenderNode& node,
        const std::vector<WGPUTextureView>& node_views,
        const void* uniform_data,
        std::size_t uniform_size,
        FrameResources& resources) {
        return bind_single_texture(input_view(graph, node, 0, node_views), uniform_data,
                                   uniform_size, resources);
    }

    [[nodiscard]] WGPUBindGroup bind_single_texture(
        WGPUTextureView source,
        const void* uniform_data,
        std::size_t uniform_size,
        FrameResources& resources) {
        WGPUBuffer buffer = uniform_buffer(uniform_data, uniform_size, resources);
        WGPUBindGroupEntry sampler = WGPU_BIND_GROUP_ENTRY_INIT;
        sampler.binding = 1;
        sampler.sampler = sampler_;
        return create_bind_group(
            LayoutId::SingleTexture,
            {
                buffer_entry(0, buffer, uniform_size),
                sampler,
                texture_entry_binding(2, source),
            },
            resources);
    }

    [[nodiscard]] static float scalar_value(const PropValue& value, float fallback) noexcept {
        if (const auto* number = std::get_if<double>(&value)) {
            return static_cast<float>(*number);
        }
        if (const auto* boolean = std::get_if<bool>(&value)) {
            return *boolean ? 1.0F : 0.0F;
        }
        return fallback;
    }

    [[nodiscard]] static glm::vec3 color_value(
        const PropValue& value,
        glm::vec3 fallback) noexcept {
        if (const auto* color = std::get_if<glm::dvec3>(&value)) {
            return glm::vec3(*color);
        }
        return fallback;
    }

    [[nodiscard]] static std::array<float, 32> default_params(PixelOpKind kind) noexcept {
        std::array<float, 32> values{};
        switch (kind) {
        case PixelOpKind::BrightnessContrast:
            break;
        case PixelOpKind::Curves:
            break;
        case PixelOpKind::HueSaturation:
            values[5] = 100.0F; // colorize saturation
            values[6] = 50.0F;  // colorize lightness
            break;
        case PixelOpKind::ChangeColor:
            values[0] = 1.0F;
            values[6] = 20.0F;
            values[7] = 10.0F;
            break;
        case PixelOpKind::Fill:
            values[0] = 1.0F;
            values[3] = 100.0F;
            break;
        case PixelOpKind::Invert:
            values[0] = 1.0F;
            values[1] = 1.0F;
            values[2] = 1.0F;
            values[3] = 100.0F;
            break;
        case PixelOpKind::TriTone:
            values[3] = 0.5F;
            values[4] = 0.5F;
            values[5] = 0.5F;
            values[6] = 1.0F;
            values[7] = 1.0F;
            values[8] = 1.0F;
            values[9] = 100.0F;
            break;
        case PixelOpKind::MotionTile:
            values[0] = 100.0F;
            values[1] = 100.0F;
            values[2] = 0.5F;
            values[3] = 0.5F;
            values[4] = 0.0F;
            values[5] = 1.0F; // wrap
            break;
        case PixelOpKind::Transform:
            break;
        }
        return values;
    }

    static void pack_fused_op(
        FusedUniforms& uniforms,
        std::uint32_t index,
        const PixelOp& op) {
        const std::uint32_t base = index * 32U;
        const auto& parameters = op.parameters;
        const auto scalar_at = [&](std::size_t parameter, float fallback) {
            return parameter < parameters.size()
                ? scalar_value(parameters[parameter], fallback)
                : fallback;
        };
        const auto set = [&](std::uint32_t slot, float value) {
            uniforms.params[base + slot][0] = value;
        };
        const auto current = [&](std::uint32_t slot) {
            return uniforms.params[base + slot][0];
        };

        switch (op.kind) {
        case PixelOpKind::BrightnessContrast:
            set(0, scalar_at(0, current(0)));
            set(1, scalar_at(1, current(1)));
            set(2, scalar_at(2, current(2)));
            break;
        case PixelOpKind::Curves:
            for (std::uint32_t channel = 0; channel < 4U; ++channel) {
                if (channel >= parameters.size()) {
                    continue;
                }
                const auto* curve = std::get_if<CurveLUT>(&parameters[channel]);
                if (curve == nullptr) {
                    continue;
                }
                for (std::uint32_t sample = 0; sample < CurveLUT::kSampleCount; ++sample) {
                    uniforms.curve_lut[index * CurveLUT::kSampleCount + sample][channel]
                        = curve->samples[sample];
                }
            }
            break;
        case PixelOpKind::HueSaturation:
            for (std::uint32_t slot = 0; slot < 25U; ++slot) {
                set(slot, scalar_at(slot, current(slot)));
            }
            break;
        case PixelOpKind::ChangeColor:
            if (!parameters.empty()) {
                const glm::vec3 color = color_value(
                    parameters[0],
                    glm::vec3(current(0), current(1), current(2)));
                set(0, color.r);
                set(1, color.g);
                set(2, color.b);
            }
            set(3, scalar_at(1, current(3)));
            set(4, scalar_at(2, current(4)));
            set(5, scalar_at(3, current(5)));
            set(6, scalar_at(4, current(6)));
            set(7, scalar_at(5, current(7)));
            break;
        case PixelOpKind::Fill:
            if (!parameters.empty()) {
                const glm::vec3 color = color_value(
                    parameters[0],
                    glm::vec3(current(0), current(1), current(2)));
                set(0, color.r);
                set(1, color.g);
                set(2, color.b);
            }
            set(3, scalar_at(1, current(3)));
            break;
        case PixelOpKind::Invert:
            set(0, scalar_at(0, current(0)));
            set(1, scalar_at(1, current(1)));
            set(2, scalar_at(2, current(2)));
            set(3, scalar_at(3, current(3)));
            break;
        case PixelOpKind::TriTone:
            if (parameters.size() > 0) {
                const glm::vec3 color = color_value(
                    parameters[0],
                    glm::vec3(current(0), current(1), current(2)));
                set(0, color.r);
                set(1, color.g);
                set(2, color.b);
            }
            if (parameters.size() > 1) {
                const glm::vec3 color = color_value(
                    parameters[1],
                    glm::vec3(current(3), current(4), current(5)));
                set(3, color.r);
                set(4, color.g);
                set(5, color.b);
            }
            if (parameters.size() > 2) {
                const glm::vec3 color = color_value(
                    parameters[2],
                    glm::vec3(current(6), current(7), current(8)));
                set(6, color.r);
                set(7, color.g);
                set(8, color.b);
            }
            set(9, scalar_at(3, current(9)));
            break;
        case PixelOpKind::MotionTile:
            for (std::uint32_t slot = 0; slot < 6U; ++slot) {
                set(slot, scalar_at(slot, current(slot)));
            }
            break;
        case PixelOpKind::Transform:
            break;
        }
    }

    [[nodiscard]] FusedBindGroups draw_fused(
        const RenderGraph& graph,
        const RenderNode& node,
        const std::vector<WGPUTextureView>& node_views,
        FrameResources& resources) {
        FusedUniforms uniforms;
        uniforms.width = static_cast<float>(composition_width_);
        uniforms.height = static_cast<float>(composition_height_);
        for (std::uint32_t table = 0; table < 8U; ++table) {
            for (std::uint32_t sample = 0; sample < CurveLUT::kSampleCount; ++sample) {
                const float value =
                    static_cast<float>(sample) / static_cast<float>(CurveLUT::kSampleCount - 1);
                for (std::uint32_t channel = 0; channel < 4U; ++channel) {
                    uniforms.curve_lut[table * CurveLUT::kSampleCount + sample][channel] = value;
                }
            }
        }

        glm::dmat4 world(1.0);
        bool has_transform = false;
        std::uint32_t op_count = 0;
        for (const PixelOp& op : node.pixel_ops) {
            if (op.kind == PixelOpKind::Transform) {
                world = world * op.matrix;
                has_transform = true;
                continue;
            }
            if (op_count >= 8U) {
                throw std::runtime_error("fused pixel-op chain exceeds eight stages");
            }
            const std::uint32_t base = op_count * 32U;
            const std::array<float, 32> defaults = default_params(op.kind);
            for (std::uint32_t slot = 0; slot < 32U; ++slot) {
                uniforms.params[base + slot][0] = defaults[slot];
            }
            pack_fused_op(uniforms, op_count, op);
            uniforms.kinds[op_count] = {
                static_cast<std::uint32_t>(op.kind),
                op.kind == PixelOpKind::MotionTile ? 1U : 0U,
                0U,
                0U,
            };
            ++op_count;
        }
        uniforms.op_count = op_count;

        if (has_transform) {
            glm::dmat4 scale(1.0);
            scale[0][0] = 1.0 / static_cast<double>(composition_width_);
            scale[1][1] = 1.0 / static_cast<double>(composition_height_);
            glm::dmat4 inverse_scale(1.0);
            inverse_scale[0][0] = static_cast<double>(composition_width_);
            inverse_scale[1][1] = static_cast<double>(composition_height_);
            const glm::dmat4 normalized = scale * world * inverse_scale;
            const glm::dmat4 inverse = glm::inverse(normalized);
            for (glm::length_t column = 0; column < 4; ++column) {
                for (glm::length_t row = 0; row < 4; ++row) {
                    const double value = inverse[column][row];
                    if (!std::isfinite(value)) {
                        throw std::runtime_error("fused transform matrix is singular");
                    }
                    uniforms.inverse_transform[column][row] = static_cast<float>(value);
                }
            }
            uniforms.has_transform = 1;
        }

        WGPUBuffer buffer = uniform_buffer(&uniforms, sizeof(uniforms), resources);
        WGPUBindGroupEntry sampler = WGPU_BIND_GROUP_ENTRY_INIT;
        sampler.binding = 1;
        sampler.sampler = sampler_;

        FusedBindGroups result;
        result.input = create_bind_group_with_layout(
            fused_input_layout,
            {
                texture_entry_binding(0, input_view(graph, node, 0, node_views)),
                sampler,
            },
            resources);
        result.params = create_bind_group_with_layout(
            fused_params_layout,
            {buffer_entry(0, buffer, sizeof(uniforms))},
            resources);
        return result;
    }

    [[nodiscard]] ComputeUniforms compute_uniforms_for(
        const RenderNode& node,
        ComputeEffect effect,
        std::uint32_t pass) const {
        ComputeUniforms uniforms;
        uniforms.width = width_;
        uniforms.height = height_;
        uniforms.pass = pass;
        const float pixel_scale = std::min(
            static_cast<float>(width_) / static_cast<float>(composition_width_),
            static_cast<float>(height_) / static_cast<float>(composition_height_));
        const auto& parameters = node.parameters;
        const auto scalar_at = [&](std::size_t index, float fallback) {
            return index < parameters.size()
                ? scalar_value(parameters[index], fallback)
                : fallback;
        };
        const auto color_at = [&](std::size_t index, glm::vec3 fallback) {
            return index < parameters.size()
                ? color_value(parameters[index], fallback)
                : fallback;
        };

        switch (effect) {
        case ComputeEffect::DeepGlow:
            uniforms.values[0] = {
                scalar_at(0, 0.2F),
                scalar_at(1, 20.0F) * pixel_scale,
                scalar_at(2, 1.0F),
                0.0F,
            };
            {
                const glm::vec3 tint = color_at(3, glm::vec3(1.0F));
                uniforms.values[1] = {tint.r, tint.g, tint.b, 0.0F};
            }
            uniforms.values[2] = {scalar_at(4, 1.0F), scalar_at(5, 1.0F), 0.0F, 0.0F};
            break;
        case ComputeEffect::BlurMoCurves:
            uniforms.values[0] = {
                scalar_at(0, 0.0F) * pixel_scale,
                scalar_at(1, 0.0F),
                scalar_at(2, 8.0F),
                0.0F,
            };
            uniforms.values[1] = {scalar_at(3, 1.0F), scalar_at(4, 1.0F), 0.0F, 0.0F};
            break;
        case ComputeEffect::EdgeRays:
            uniforms.values[0] = {
                scalar_at(0, 100.0F),
                scalar_at(1, 100.0F) * pixel_scale,
                scalar_at(2, 16.0F),
                0.0F,
            };
            {
                const glm::vec3 tint = color_at(3, glm::vec3(1.0F));
                uniforms.values[1] = {tint.r, tint.g, tint.b, 0.0F};
            }
            uniforms.values[2] = {scalar_at(4, 0.5F), scalar_at(5, 0.5F), 0.0F, 0.0F};
            break;
        case ComputeEffect::UnsharpMask:
            uniforms.values[0] = {
                scalar_at(0, 5.0F) * pixel_scale,
                scalar_at(1, 50.0F),
                scalar_at(2, 0.0F),
                0.0F,
            };
            break;
        case ComputeEffect::TurbulentDisplace:
            uniforms.values[0] = {
                scalar_at(0, 0.0F) * pixel_scale,
                scalar_at(1, 50.0F),
                scalar_at(2, 2.0F),
                0.0F,
            };
            uniforms.values[1] = {scalar_at(3, 0.0F), scalar_at(4, 0.0F), 0.0F, 0.0F};
            break;
        case ComputeEffect::RippleDissolve:
            uniforms.values[0] = {
                scalar_at(0, 0.0F) * pixel_scale,
                scalar_at(1, 10.0F),
                scalar_at(2, 0.0F),
                0.0F,
            };
            uniforms.values[1] = {
                scalar_at(3, 0.5F),
                scalar_at(4, 0.5F),
                scalar_at(5, 0.0F),
                0.0F,
            };
            break;
        case ComputeEffect::DropShadow:
            uniforms.values[0] = {
                scalar_at(0, 5.0F) * pixel_scale,
                scalar_at(1, 135.0F),
                scalar_at(2, 10.0F) * pixel_scale,
                0.0F,
            };
            {
                const glm::vec3 color = color_at(3, glm::vec3(0.0F));
                uniforms.values[1] = {color.r, color.g, color.b, 0.0F};
            }
            uniforms.values[2] = {scalar_at(4, 50.0F), 0.0F, 0.0F, 0.0F};
            break;
        case ComputeEffect::BevelAlpha:
            uniforms.values[0] = {
                scalar_at(0, 5.0F),
                scalar_at(1, 50.0F),
                scalar_at(2, 135.0F),
                0.0F,
            };
            {
                const glm::vec3 color = color_at(3, glm::vec3(1.0F));
                uniforms.values[1] = {color.r, color.g, color.b, 0.0F};
            }
            break;
        case ComputeEffect::StylizeLed:
            uniforms.values[0] = {
                scalar_at(0, 8.0F) * pixel_scale,
                scalar_at(1, 50.0F),
                scalar_at(2, 10.0F),
                0.0F,
            };
            {
                const glm::vec3 tint = color_at(3, glm::vec3(1.0F));
                uniforms.values[1] = {tint.r, tint.g, tint.b, 0.0F};
            }
            uniforms.values[2] = {scalar_at(4, 0.0F), 0.0F, 0.0F, 0.0F};
            break;
        case ComputeEffect::StylizeJpeg:
            uniforms.values[0] = {
                scalar_at(0, 0.0F),
                scalar_at(1, 8.0F) * pixel_scale,
                scalar_at(2, 2.0F),
                scalar_at(3, 0.0F),
            };
            break;
        case ComputeEffect::StylizeFolded:
            uniforms.values[0] = {
                scalar_at(0, 50.0F),
                scalar_at(1, 50.0F),
                scalar_at(2, 135.0F),
                0.0F,
            };
            {
                const glm::vec3 color = color_at(3, glm::vec3(1.0F));
                uniforms.values[1] = {color.r, color.g, color.b, 0.0F};
            }
            uniforms.values[2] = {scalar_at(4, 0.0F), 0.0F, 0.0F, 0.0F};
            break;
        case ComputeEffect::Count:
            break;
        }
        return uniforms;
    }

    [[nodiscard]] WGPUTextureView acquire_scratch(FrameResources& resources) {
        TextureDesc desc;
        desc.width = width_;
        desc.height = height_;
        desc.format = WGPUTextureFormat_RGBA16Float;
        desc.usage |= WGPUTextureUsage_StorageBinding;
        desc.label = "lunar-compute-scratch";
        TextureLease lease = acquire_target(desc);
        if (!lease) {
            throw std::runtime_error("texture pool could not allocate a compute scratch target");
        }
        resources.textures.push_back(std::move(lease));
        WGPUTextureView view = create_view(resources.textures.back().get(), "lunar-compute-scratch-view");
        if (view == nullptr) {
            throw std::runtime_error("failed to create a compute scratch view");
        }
        resources.views.push_back(view);
        return view;
    }

    void encode_compute(
        WGPUCommandEncoder encoder,
        WGPUComputePipeline pipeline,
        WGPUBindGroup input_group,
        WGPUBindGroup params_group) {
        WGPUComputePassDescriptor descriptor = WGPU_COMPUTE_PASS_DESCRIPTOR_INIT;
        descriptor.label = sv("lunar-compute-pass");
        WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(encoder, &descriptor);
        if (pass == nullptr) {
            throw std::runtime_error("failed to begin a Dawn compute pass");
        }
        wgpuComputePassEncoderSetPipeline(pass, pipeline);
        wgpuComputePassEncoderSetBindGroup(pass, 0, input_group, 0, nullptr);
        wgpuComputePassEncoderSetBindGroup(pass, 1, params_group, 0, nullptr);
        wgpuComputePassEncoderDispatchWorkgroups(
            pass,
            (width_ + 7U) / 8U,
            (height_ + 7U) / 8U,
            1);
        wgpuComputePassEncoderEnd(pass);
        wgpuComputePassEncoderRelease(pass);
    }

    void execute_compute(
        WGPUCommandEncoder encoder,
        const RenderNode& node,
        NodeIndex node_index,
        const std::vector<WGPUTextureView>& node_views,
        FrameResources& resources,
        Precision precision) {
        if (precision != Precision::Half) {
            throw std::runtime_error("compute effects currently require Half precision");
        }
        const auto effect = classify_compute(node.effect_match_name);
        if (!effect.has_value()) {
            throw std::runtime_error(
                "unsupported compute effect: " + node.effect_match_name);
        }
        if (node.inputs.empty() || node.inputs[0] == kInvalidNode) {
            throw std::runtime_error("compute effect has no input");
        }
        const WGPUTextureView source = node_views[node.inputs[0]];
        if (source == nullptr) {
            throw std::runtime_error("compute effect input is not rendered");
        }
        const WGPUTextureView output = node_views[node_index];
        if (output == nullptr) {
            throw std::runtime_error("compute effect output is not allocated");
        }

        const std::uint32_t pass_count = compute_pass_count(*effect);
        std::vector<WGPUTextureView> scratch;
        for (std::uint32_t pass = 1; pass < pass_count; ++pass) {
            scratch.push_back(acquire_scratch(resources));
        }

        const WGPUComputePipeline pipeline = compute_pipeline_for(*effect);
        for (std::uint32_t pass = 0; pass < pass_count; ++pass) {
            WGPUTextureView input = source;
            WGPUTextureView secondary = dummy_view;
            WGPUTextureView target = (pass + 1 == pass_count)
                ? output
                : scratch[pass];

            if (*effect == ComputeEffect::DeepGlow) {
                if (pass == 1) {
                    input = scratch[0];
                } else if (pass == 2) {
                    input = scratch[1];
                } else if (pass == 3) {
                    secondary = scratch[2];
                }
            } else if (*effect == ComputeEffect::DropShadow) {
                if (pass == 1) {
                    input = scratch[0];
                } else if (pass == 2) {
                    input = scratch[1];
                } else if (pass == 3) {
                    secondary = scratch[2];
                }
            } else if (*effect == ComputeEffect::UnsharpMask) {
                if (pass == 1) {
                    input = scratch[0];
                } else if (pass == 2) {
                    secondary = scratch[1];
                }
            }

            const ComputeUniforms uniforms = compute_uniforms_for(node, *effect, pass);
            WGPUBuffer uniform = uniform_buffer(&uniforms, sizeof(uniforms), resources);
            WGPUBindGroupEntry sampler = WGPU_BIND_GROUP_ENTRY_INIT;
            sampler.binding = 1;
            sampler.sampler = sampler_;

            WGPUBindGroup input_group = create_bind_group_with_layout(
                compute_input_layout,
                {
                    texture_entry_binding(0, input),
                    sampler,
                    texture_entry_binding(2, secondary),
                    texture_entry_binding(3, target),
                },
                resources);
            WGPUBindGroup params_group = create_bind_group_with_layout(
                compute_params_layout,
                {buffer_entry(0, uniform, sizeof(uniforms))},
                resources);
            encode_compute(encoder, pipeline, input_group, params_group);
        }
    }

    [[nodiscard]] WGPUBindGroup draw_mask(
        const RenderGraph& graph,
        const RenderNode& node,
        const std::vector<WGPUTextureView>& node_views,
        FrameResources& resources) {
        const float width = static_cast<float>(composition_width_);
        const float height = static_cast<float>(composition_height_);
        std::vector<GpuMask> masks;
        std::vector<GpuSegment> segments;
        masks.reserve(node.masks.size());

        for (const MaskPathValue& path : node.masks) {
            if (path.vertices.size() < 3) {
                throw std::runtime_error("mask path needs at least three vertices");
            }

            GpuMask mask{};
            mask.segment_offset = static_cast<std::uint32_t>(segments.size());
            mask.segment_count = static_cast<std::uint32_t>(path.vertices.size());
            mask.flags = path.inverted ? kMaskFlagInverted : 0U;
            mask.feather = static_cast<float>(std::max(0.0, path.feather));
            mask.expansion = static_cast<float>(path.expansion);
            mask.opacity = static_cast<float>(std::clamp(path.opacity, 0.0, 1.0));
            mask.bbox_min_x = std::numeric_limits<float>::max();
            mask.bbox_min_y = std::numeric_limits<float>::max();
            mask.bbox_max_x = std::numeric_limits<float>::lowest();
            mask.bbox_max_y = std::numeric_limits<float>::lowest();

            const auto include_point = [&mask](const glm::dvec2& point) {
                mask.bbox_min_x = std::min(mask.bbox_min_x, static_cast<float>(point.x));
                mask.bbox_min_y = std::min(mask.bbox_min_y, static_cast<float>(point.y));
                mask.bbox_max_x = std::max(mask.bbox_max_x, static_cast<float>(point.x));
                mask.bbox_max_y = std::max(mask.bbox_max_y, static_cast<float>(point.y));
            };

            for (std::size_t index = 0; index < path.vertices.size(); ++index) {
                const MaskVertex& current = path.vertices[index];
                const MaskVertex& next = path.vertices[(index + 1) % path.vertices.size()];

                const glm::dvec2 p0 = current.position;
                const glm::dvec2 p1 = current.position + current.out_tangent;
                const glm::dvec2 p2 = next.position + next.in_tangent;
                const glm::dvec2 p3 = next.position;
                include_point(p0);
                include_point(p1);
                include_point(p2);
                include_point(p3);

                GpuSegment segment{};
                segment.p0[0] = static_cast<float>(p0.x);
                segment.p0[1] = static_cast<float>(p0.y);
                segment.p1[0] = static_cast<float>(p1.x);
                segment.p1[1] = static_cast<float>(p1.y);
                segment.p2[0] = static_cast<float>(p2.x);
                segment.p2[1] = static_cast<float>(p2.y);
                segment.p3[0] = static_cast<float>(p3.x);
                segment.p3[1] = static_cast<float>(p3.y);
                segments.push_back(segment);
            }

            const float inflation = static_cast<float>(
                2.0 * std::max(path.feather, 0.5) + std::abs(path.expansion) + 1.0);
            mask.bbox_min_x -= inflation;
            mask.bbox_min_y -= inflation;
            mask.bbox_max_x += inflation;
            mask.bbox_max_y += inflation;
            masks.push_back(mask);
        }

        MaskUniforms uniforms{};
        uniforms.width = width;
        uniforms.height = height;
        uniforms.mask_count = static_cast<std::uint32_t>(masks.size());
        uniforms.subdivisions = node.mask_quality == LayerQuality::Draft ? 4U : 16U;

        WGPUBuffer uniform = uniform_buffer(&uniforms, sizeof(uniforms), resources);
        WGPUBuffer mask_buffer = storage_buffer(
            masks.data(),
            masks.size() * sizeof(GpuMask),
            resources);
        WGPUBuffer segment_buffer = storage_buffer(
            segments.data(),
            segments.size() * sizeof(GpuSegment),
            resources);
        WGPUBindGroupEntry sampler = WGPU_BIND_GROUP_ENTRY_INIT;
        sampler.binding = 3;
        sampler.sampler = sampler_;

        return create_bind_group(
            LayoutId::Mask,
            {
                buffer_entry(0, uniform, sizeof(uniforms)),
                buffer_entry(1, mask_buffer, masks.size() * sizeof(GpuMask)),
                buffer_entry(2, segment_buffer, segments.size() * sizeof(GpuSegment)),
                sampler,
                texture_entry_binding(4, input_view(graph, node, 0, node_views)),
            },
            resources);
    }

    [[nodiscard]] WGPUBindGroup draw_blend(
        const RenderGraph& graph,
        const RenderNode& node,
        const std::vector<WGPUTextureView>& node_views,
        FrameResources& resources) {
        BlendUniforms uniforms{};
        uniforms.blend_mode = static_cast<std::uint32_t>(node.blend);
        uniforms.matte_mode = static_cast<std::uint32_t>(node.track_matte);
        uniforms.opacity = static_cast<float>(std::clamp(node.opacity, 0.0, 1.0));
        uniforms.matte_opacity = static_cast<float>(std::clamp(node.matte_opacity, 0.0, 1.0));

        WGPUBuffer buffer = uniform_buffer(&uniforms, sizeof(uniforms), resources);
        WGPUBindGroupEntry sampler = WGPU_BIND_GROUP_ENTRY_INIT;
        sampler.binding = 1;
        sampler.sampler = sampler_;

        return create_bind_group(
            LayoutId::Blend,
            {
                buffer_entry(0, buffer, sizeof(uniforms)),
                sampler,
                texture_entry_binding(2, input_view(graph, node, 0, node_views)),
                texture_entry_binding(3, input_view(graph, node, 1, node_views)),
                texture_entry_binding(4, input_view(graph, node, 2, node_views)),
            },
            resources);
    }

    [[nodiscard]] WGPUBindGroup draw_transform(
        const RenderGraph& graph,
        const RenderNode& node,
        const std::vector<WGPUTextureView>& node_views,
        FrameResources& resources) {
        glm::dmat4 world(1.0);
        bool has_transform = false;
        for (const PixelOp& op : node.pixel_ops) {
            if (op.kind != PixelOpKind::Transform) {
                throw std::runtime_error(
                    "PixelOp color stages are implemented in M4.1");
            }
            if (has_transform) {
                throw std::runtime_error("multiple transform stages in one PixelOp node");
            }
            world = op.matrix;
            has_transform = true;
        }

        glm::dmat4 scale(1.0);
        scale[0][0] = 1.0 / static_cast<double>(composition_width_);
        scale[1][1] = 1.0 / static_cast<double>(composition_height_);
        glm::dmat4 inverse_scale(1.0);
        inverse_scale[0][0] = static_cast<double>(composition_width_);
        inverse_scale[1][1] = static_cast<double>(composition_height_);

        const glm::dmat4 normalized = scale * world * inverse_scale;
        const glm::dmat4 inverse = glm::inverse(normalized);
        glm::mat4 upload(1.0F);
        for (glm::length_t column = 0; column < 4; ++column) {
            for (glm::length_t row = 0; row < 4; ++row) {
                const double value = inverse[column][row];
                if (!std::isfinite(value)) {
                    throw std::runtime_error("transform matrix is singular");
                }
                upload[column][row] = static_cast<float>(value);
            }
        }

        return draw_single_texture(
            graph,
            node,
            node_views,
            &upload,
            sizeof(upload),
            resources);
    }

    [[nodiscard]] WGPUBindGroup draw_display(
        const RenderGraph& graph,
        const RenderNode& node,
        const std::vector<WGPUTextureView>& node_views,
        FrameResources& resources) {
        const float unused[4] = {0.0F, 0.0F, 0.0F, 0.0F};
        return draw_single_texture(
            graph,
            node,
            node_views,
            unused,
            sizeof(unused),
            resources);
    }

    [[nodiscard]] WGPUBuffer encode_readback(
        WGPUCommandEncoder encoder, WGPUTexture texture, std::uint32_t bytes_per_row,
        std::uint64_t readback_size, FrameResources& resources) {
        WGPUBufferDescriptor buffer_descriptor = WGPU_BUFFER_DESCRIPTOR_INIT;
        buffer_descriptor.label = sv("lunar-readback");
        buffer_descriptor.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
        buffer_descriptor.size = readback_size;
        const auto readback = wgpuDeviceCreateBuffer(device->device(), &buffer_descriptor);
        if (readback == nullptr) {
            throw std::runtime_error("failed to create a readback buffer");
        }
        resources.buffers.push_back(readback);

        WGPUTexelCopyTextureInfo source = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        source.texture = texture;
        if (source.texture == nullptr) {
            throw std::runtime_error("render graph root has no texture");
        }
        source.mipLevel = 0;
        source.origin = WGPU_ORIGIN_3D_INIT;
        source.aspect = WGPUTextureAspect_All;

        WGPUTexelCopyBufferInfo destination = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
        destination.buffer = readback;
        destination.layout.offset = 0;
        destination.layout.bytesPerRow = bytes_per_row;
        destination.layout.rowsPerImage = height_;

        WGPUExtent3D extent = WGPU_EXTENT_3D_INIT;
        extent.width = width_;
        extent.height = height_;
        extent.depthOrArrayLayers = 1;
        wgpuCommandEncoderCopyTextureToBuffer(encoder, &source, &destination, &extent);

        return readback;
    }

    void encode_presentation(WGPUCommandEncoder encoder, WGPUTextureView root,
                             const PresentationTarget& output, FrameResources& resources) {
        if (!presentation_shader) {
            presentation_shader = ShaderModule::create(
                device->instance(), device->device(), shader_directory / "viewport.wgsl");
        }
        if (presentation_pipeline == nullptr || presentation_format != output.format) {
            auto pipeline = create_fullscreen_pipeline(
                presentation_shader->get(), pipeline_layouts[static_cast<std::size_t>(LayoutId::SingleTexture)],
                output.format);
            if (presentation_pipeline != nullptr) {
                wgpuRenderPipelineRelease(presentation_pipeline);
            }
            presentation_pipeline = pipeline;
            presentation_format = output.format;
        }
        const double scale = output.view.device_pixel_ratio;
        const double zoom = viewport_zoom(output.surface, output.composition, output.view);
        const double width = output.composition.width * zoom * scale;
        const double height = output.composition.height * zoom * scale;
        const PresentationUniforms uniforms{
            static_cast<float>((output.surface.width - width) / 2.0 + output.view.pan_x * scale),
            static_cast<float>((output.surface.height - height) / 2.0 + output.view.pan_y * scale),
            static_cast<float>(width),
            static_cast<float>(height),
            static_cast<float>(12.0 * scale),
            output.view.channels,
            output.view.checkerboard ? 1U : 0U,
        };
        const auto group = bind_single_texture(root, &uniforms, sizeof(uniforms), resources);
        encode_pass(encoder, output.texture, presentation_pipeline, group);
    }

    [[nodiscard]] RenderReadback execute(
        const RenderGraph& graph, const PresentationTarget* presentation = nullptr) {
        if (graph.root >= graph.nodes.size()) {
            throw std::runtime_error("render graph has no valid root");
        }
        if (graph.config.width == 0 || graph.config.height == 0) {
            throw std::runtime_error("render graph has a zero-sized target");
        }

        width_ = graph.config.width;
        height_ = graph.config.height;
        composition_width_ = graph.composition_width == 0 ? width_ : graph.composition_width;
        composition_height_ = graph.composition_height == 0 ? height_ : graph.composition_height;
        const Precision precision = graph.config.precision;
        const WGPUTextureFormat format = texture_format(precision);

        TextureDesc desc;
        desc.width = width_;
        desc.height = height_;
        desc.format = format;
        desc.usage |= WGPUTextureUsage_StorageBinding;
        desc.label = "lunar-node";

        enum class NodeWork : std::uint8_t { Unused, Render, Cached };
        std::vector<NodeWork> work(graph.nodes.size(), NodeWork::Unused);
        std::vector<TextureLease> targets(graph.nodes.size());
        RenderExecutionStats stats;
        std::vector<NodeIndex> stack{graph.root};
        while (!stack.empty()) {
            const NodeIndex index = stack.back();
            stack.pop_back();
            if (index >= graph.nodes.size() || work[index] != NodeWork::Unused) {
                continue;
            }
            const RenderNode& node = graph.nodes[index];
            if (node.status == RenderNodeStatus::Ready && node.cache_key != 0) {
                targets[index] = take_cached_node(node.cache_key, desc);
                if (targets[index]) {
                    work[index] = NodeWork::Cached;
                    ++stats.cached_nodes;
                    continue;
                }
            }
            work[index] = NodeWork::Render;
            ++stats.rendered_nodes;
            for (const NodeIndex input : graph.nodes[index].inputs) {
                if (input != kInvalidNode) {
                    stack.push_back(input);
                }
            }
        }

        for (NodeIndex index = 0; index < graph.nodes.size(); ++index) {
            if (work[index] != NodeWork::Render) {
                continue;
            }
            const RenderNode& node = graph.nodes[index];
            if (node.status != RenderNodeStatus::Ready) {
                throw std::runtime_error(
                    "cannot render " + std::string(render_node_kind_name(node.kind))
                    + " node with status "
                    + std::string(render_node_status_name(node.status)));
            }
            switch (node.kind) {
            case RenderNodeKind::SolidColor:
            case RenderNodeKind::MaskRaster:
            case RenderNodeKind::CompositeBlend:
            case RenderNodeKind::OCIODisplay:
                break;
            case RenderNodeKind::PixelOp:
                break;
            case RenderNodeKind::ComputeFX:
                break;
            case RenderNodeKind::MediaDecode:
            case RenderNodeKind::TextRaster:
            case RenderNodeKind::ShapeVector:
            case RenderNodeKind::TemporalML:
            case RenderNodeKind::Scene3DPBR:
            case RenderNodeKind::PluginIPC:
            case RenderNodeKind::Precomp:
                throw std::runtime_error(
                    "cannot render " + std::string(render_node_kind_name(node.kind))
                    + " with the current executor");
            }
        }

        FrameResources resources;
        std::vector<WGPUTextureView> node_views(graph.nodes.size(), nullptr);
        std::vector<WGPUTexture> node_textures(graph.nodes.size(), nullptr);

        for (NodeIndex index = 0; index < graph.nodes.size(); ++index) {
            if (work[index] == NodeWork::Unused) {
                continue;
            }
            if (!targets[index]) {
                targets[index] = acquire_target(desc);
            }
            if (!targets[index]) {
                throw std::runtime_error("texture pool could not allocate a graph node target");
            }
            node_textures[index] = targets[index].get();
            node_views[index] = create_view(node_textures[index], "lunar-node-view");
            if (node_views[index] == nullptr) {
                throw std::runtime_error("failed to create a node texture view");
            }
            resources.views.push_back(node_views[index]);
        }

        WGPUCommandEncoderDescriptor encoder_descriptor = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
        encoder_descriptor.label = sv("lunar-frame");
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device->device(), &encoder_descriptor);
        if (encoder == nullptr) {
            throw std::runtime_error("failed to create a Dawn command encoder");
        }

        WGPUBuffer readback = nullptr;
        const std::uint32_t pixel_bytes = bytes_per_pixel(precision);
        const std::uint32_t bytes_per_row = ((width_ * pixel_bytes + 255U) / 256U) * 256U;
        const std::uint64_t readback_size = static_cast<std::uint64_t>(bytes_per_row) * height_;

        try {
            for (NodeIndex index = 0; index < graph.nodes.size(); ++index) {
                if (work[index] != NodeWork::Render) {
                    continue;
                }
                const RenderNode& node = graph.nodes[index];
                WGPUBindGroup bind_group = nullptr;
                ShaderId shader = ShaderId::Solid;
                switch (node.kind) {
                case RenderNodeKind::SolidColor:
                    shader = ShaderId::Solid;
                    bind_group = draw_solid(node, resources);
                    break;
                case RenderNodeKind::MaskRaster:
                    shader = ShaderId::Mask;
                    bind_group = draw_mask(graph, node, node_views, resources);
                    break;
                case RenderNodeKind::PixelOp: {
                    bool only_transform = true;
                    for (const PixelOp& op : node.pixel_ops) {
                        if (op.kind != PixelOpKind::Transform) {
                            only_transform = false;
                            break;
                        }
                    }
                    if (!only_transform) {
                        const FusedBindGroups groups =
                            draw_fused(graph, node, node_views, resources);
                        encode_pass(
                            encoder,
                            node_views[index],
                            pipeline_for(ShaderId::FusedPixelOps, precision),
                            groups.input,
                            groups.params);
                        continue;
                    }
                    shader = ShaderId::Transform;
                    bind_group = draw_transform(graph, node, node_views, resources);
                    break;
                }
                case RenderNodeKind::CompositeBlend:
                    shader = ShaderId::Blend;
                    bind_group = draw_blend(graph, node, node_views, resources);
                    break;
                case RenderNodeKind::ComputeFX:
                    execute_compute(
                        encoder,
                        node,
                        index,
                        node_views,
                        resources,
                        precision);
                    continue;
                case RenderNodeKind::OCIODisplay:
                    shader = ShaderId::Display;
                    bind_group = draw_display(graph, node, node_views, resources);
                    break;
                default:
                    throw std::runtime_error("unsupported node reached the executor");
                }

                encode_pass(
                    encoder,
                    node_views[index],
                    pipeline_for(shader, precision),
                    bind_group);
            }

            const WGPUTextureView root_view = node_views[graph.root];
            if (root_view == nullptr) {
                throw std::runtime_error("render graph root has no target");
            }

            if (presentation != nullptr) {
                encode_presentation(encoder, root_view, *presentation, resources);
            } else {
                readback = encode_readback(encoder, node_textures[graph.root], bytes_per_row,
                                           readback_size, resources);
            }

            WGPUCommandBuffer command_buffer = wgpuCommandEncoderFinish(encoder, nullptr);
            if (command_buffer == nullptr) {
                throw std::runtime_error("failed to finish a Dawn command buffer");
            }
            wgpuQueueSubmit(device->queue(), 1, &command_buffer);
            wgpuCommandBufferRelease(command_buffer);
        } catch (...) {
            wgpuCommandEncoderRelease(encoder);
            throw;
        }
        wgpuCommandEncoderRelease(encoder);

        const auto retain = [&] {
            for (NodeIndex index = 0; index < graph.nodes.size(); ++index) {
                if (targets[index]) {
                    cache_node(graph.nodes[index].cache_key, std::move(targets[index]));
                }
            }
            last_stats = stats;
        };
        if (presentation != nullptr) {
            retain();
            return {};
        }

        MapState map_state;
        WGPUBufferMapCallbackInfo callback = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
        callback.mode = WGPUCallbackMode_WaitAnyOnly;
        callback.callback = on_buffer_mapped;
        callback.userdata1 = &map_state;
        const WGPUFuture future = wgpuBufferMapAsync(
            readback,
            WGPUMapMode_Read,
            0,
            readback_size,
            callback);
        WGPUFutureWaitInfo wait = WGPU_FUTURE_WAIT_INFO_INIT;
        wait.future = future;
        const WGPUWaitStatus status = wgpuInstanceWaitAny(
            device->instance(),
            1,
            &wait,
            kReadbackTimeoutNs);
        if (status != WGPUWaitStatus_Success || wait.completed == 0 || !map_state.done || !map_state.ok) {
            throw std::runtime_error("Dawn readback mapping failed");
        }

        const auto* mapped = static_cast<const std::uint8_t*>(
            wgpuBufferGetConstMappedRange(readback, 0, readback_size));
        if (mapped == nullptr) {
            wgpuBufferUnmap(readback);
            throw std::runtime_error("Dawn returned no mapped readback range");
        }

        RenderReadback result;
        result.width = width_;
        result.height = height_;
        result.pixels.resize(static_cast<std::size_t>(width_) * height_);
        for (std::uint32_t y = 0; y < height_; ++y) {
            const std::uint8_t* row = mapped + static_cast<std::size_t>(y) * bytes_per_row;
            for (std::uint32_t x = 0; x < width_; ++x) {
                const std::uint8_t* pixel = row + static_cast<std::size_t>(x) * pixel_bytes;
                glm::vec4 value(0.0F);
                if (precision == Precision::Half) {
                    const auto* halves = reinterpret_cast<const std::uint16_t*>(pixel);
                    value = glm::vec4(
                        half_to_float(halves[0]),
                        half_to_float(halves[1]),
                        half_to_float(halves[2]),
                        half_to_float(halves[3]));
                } else {
                    const auto* floats = reinterpret_cast<const float*>(pixel);
                    value = glm::vec4(floats[0], floats[1], floats[2], floats[3]);
                }
                result.pixels[static_cast<std::size_t>(y) * width_ + x] = value;
            }
        }

        wgpuBufferUnmap(readback);
        retain();
        return result;
    }

    WGPUSampler sampler_{nullptr};
    std::uint32_t width_{0};
    std::uint32_t height_{0};
    std::uint32_t composition_width_{0};
    std::uint32_t composition_height_{0};
};

std::unique_ptr<RenderExecutor> RenderExecutor::create(
    GpuDevice& device,
    TexturePool& textures,
    std::filesystem::path shader_directory) {
    if (!textures.valid()) {
        throw std::invalid_argument("render executor requires a valid texture pool");
    }

    auto impl = std::make_unique<Impl>();
    impl->device = &device;
    impl->textures = &textures;
    impl->shader_directory = std::move(shader_directory);

    WGPUSamplerDescriptor sampler_descriptor = WGPU_SAMPLER_DESCRIPTOR_INIT;
    sampler_descriptor.label = sv("lunar-node-sampler");
    sampler_descriptor.addressModeU = WGPUAddressMode_ClampToEdge;
    sampler_descriptor.addressModeV = WGPUAddressMode_ClampToEdge;
    sampler_descriptor.addressModeW = WGPUAddressMode_ClampToEdge;
    sampler_descriptor.magFilter = WGPUFilterMode_Nearest;
    sampler_descriptor.minFilter = WGPUFilterMode_Nearest;
    sampler_descriptor.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    sampler_descriptor.lodMinClamp = 0.0F;
    sampler_descriptor.lodMaxClamp = 32.0F;
    sampler_descriptor.compare = WGPUCompareFunction_Undefined;
    sampler_descriptor.maxAnisotropy = 1;
    impl->sampler_ = wgpuDeviceCreateSampler(device.device(), &sampler_descriptor);
    if (impl->sampler_ == nullptr) {
        throw std::runtime_error("failed to create the node sampler");
    }

    const std::array<const char*, 7> shader_files = {
        "solid_color.wgsl",
        "transform.wgsl",
        "mask_raster.wgsl",
        "blend.wgsl",
        "ocio_display.wgsl",
        "fx/fused_pixel_ops.wgsl",
        "fx/compute_effects.wgsl",
    };
    for (std::size_t index = 0; index < shader_files.size(); ++index) {
        impl->shaders[index] = ShaderModule::create(
            device.instance(),
            device.device(),
            impl->shader_directory / shader_files[index]);
    }

    impl->create_layouts();

    TextureDesc dummy_desc;
    dummy_desc.width = 1;
    dummy_desc.height = 1;
    dummy_desc.format = WGPUTextureFormat_RGBA16Float;
    dummy_desc.label = "lunar-dummy-matte";
    impl->dummy_texture = textures.acquire(dummy_desc);
    if (!impl->dummy_texture) {
        throw std::runtime_error("failed to allocate the dummy matte texture");
    }
    impl->dummy_view = create_view(impl->dummy_texture.get(), "lunar-dummy-matte-view");
    if (impl->dummy_view == nullptr) {
        throw std::runtime_error("failed to create the dummy matte view");
    }

    return std::unique_ptr<RenderExecutor>(new RenderExecutor(std::move(impl)));
}

RenderExecutor::RenderExecutor(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

RenderExecutor::~RenderExecutor() = default;

RenderReadback RenderExecutor::render(const RenderGraph& graph) {
    return impl_->execute(graph);
}

void RenderExecutor::render_to_view(
    const RenderGraph& graph, WGPUTextureView target, WGPUTextureFormat format,
    ViewportExtent surface, ViewportExtent composition, const ViewportView& view) {
    if (graph.root >= graph.nodes.size() || graph.nodes[graph.root].kind != RenderNodeKind::OCIODisplay
        || target == nullptr || surface.width == 0 || surface.height == 0
        || composition.width == 0 || composition.height == 0
        || !(view.device_pixel_ratio > 0.0) || !std::isfinite(view.device_pixel_ratio)
        || !std::isfinite(view.pan_x) || !std::isfinite(view.pan_y)) {
        throw std::invalid_argument("viewport requires a display graph and a valid native target");
    }
    const PresentationTarget output{target, format, surface, composition, view};
    (void)impl_->execute(graph, &output);
}

RenderExecutionStats RenderExecutor::last_execution_stats() const noexcept {
    return impl_->last_stats;
}

bool RenderExecutor::reload_shaders() {
    bool changed = false;
    for (auto& shader : impl_->shaders) {
        changed = shader->reload_if_changed() || changed;
    }
    if (impl_->presentation_shader) {
        changed = impl_->presentation_shader->reload_if_changed() || changed;
    }
    if (!changed) {
        return false;
    }
    impl_->release_pipelines();
    impl_->cache_index.clear();
    impl_->node_cache.clear();
    impl_->cached_bytes = 0;
    return true;
}

std::vector<std::uint8_t> RenderReadback::to_rgba8() const {
    std::vector<std::uint8_t> result(pixels.size() * 4U);
    for (std::size_t index = 0; index < pixels.size(); ++index) {
        const glm::vec4& pixel = pixels[index];
        for (glm::length_t channel = 0; channel < 4; ++channel) {
            const float clamped = std::clamp(pixel[channel], 0.0F, 1.0F);
            result[index * 4U + static_cast<std::size_t>(channel)] = static_cast<std::uint8_t>(
                std::lround(clamped * 255.0F));
        }
    }
    return result;
}

} // namespace lunar::gpu
