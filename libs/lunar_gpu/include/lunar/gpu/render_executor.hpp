#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

#include <glm/vec4.hpp>
#include <webgpu/webgpu.h>

#include "lunar/gpu/render_graph.hpp"
#include "lunar/gpu/viewport.hpp"

namespace lunar::gpu {

class GpuDevice;
class TexturePool;

struct RenderExecutionStats {
    std::uint32_t rendered_nodes{0};
    std::uint32_t cached_nodes{0};
};

/// CPU-readable result of one graph execution. Pixels are RGBA. When the graph
/// ends in OCIODisplay they are sRGB-encoded with straight alpha; otherwise
/// they are linear premultiplied values from the final node.
struct RenderReadback {
    std::uint32_t width{0};
    std::uint32_t height{0};
    std::vector<glm::vec4> pixels;

    [[nodiscard]] std::vector<std::uint8_t> to_rgba8() const;
};

/// Executes a logical RenderGraph with headless Dawn fullscreen passes.
///
/// The executor owns shader modules and pipelines. The supplied GpuDevice,
/// TexturePool and shader directory must outlive it. Render calls are not
/// thread-safe. Deferred nodes are rejected; no pixels are fabricated for
/// unsupported content.
///
/// render() reads pixels back for exports and Golden Frame tests.
/// render_to_view() submits the graph and presentation pass entirely on GPU.
class RenderExecutor {
public:
    [[nodiscard]] static std::unique_ptr<RenderExecutor> create(
        GpuDevice& device,
        TexturePool& textures,
        std::filesystem::path shader_directory);
    ~RenderExecutor();

    RenderExecutor(RenderExecutor&&) = delete;
    RenderExecutor& operator=(RenderExecutor&&) = delete;
    RenderExecutor(const RenderExecutor&) = delete;
    RenderExecutor& operator=(const RenderExecutor&) = delete;

    [[nodiscard]] RenderReadback render(const RenderGraph& graph);
    void render_to_view(const RenderGraph& graph, WGPUTextureView target, WGPUTextureFormat format,
                        ViewportExtent surface, ViewportExtent composition, const ViewportView& view);
    [[nodiscard]] RenderExecutionStats last_execution_stats() const noexcept;

    /// Polls every shader source and rebuilds pipelines if any file changed.
    [[nodiscard]] bool reload_shaders();

private:
    struct Impl;
    explicit RenderExecutor(std::unique_ptr<Impl> impl);

    std::unique_ptr<Impl> impl_;
};

} // namespace lunar::gpu
