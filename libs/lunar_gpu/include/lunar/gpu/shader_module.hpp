#pragma once

#include <filesystem>
#include <memory>

#include <webgpu/webgpu.h>

#include "lunar/gpu/shader_loader.hpp"

namespace lunar::gpu {

/// Owns a Dawn shader module and its hot-reloadable WGSL source. The instance
/// and device must outlive this object.
class ShaderModule {
public:
    [[nodiscard]] static std::unique_ptr<ShaderModule> create(
        WGPUInstance instance,
        WGPUDevice device,
        const std::filesystem::path& path);
    ~ShaderModule();

    ShaderModule(ShaderModule&&) = delete;
    ShaderModule& operator=(ShaderModule&&) = delete;
    ShaderModule(const ShaderModule&) = delete;
    ShaderModule& operator=(const ShaderModule&) = delete;

    /// Recompiles after the file changes. The previous module and source stay
    /// authoritative if the new WGSL fails to compile. Intended to be polled
    /// at a Debug frame boundary.
    [[nodiscard]] bool reload_if_changed();

    [[nodiscard]] WGPUShaderModule get() const noexcept;
    [[nodiscard]] const ShaderSource& source() const noexcept;

private:
    ShaderModule(
        WGPUInstance instance,
        WGPUDevice device,
        ShaderSource source,
        WGPUShaderModule module);

    WGPUInstance instance_{nullptr};
    WGPUDevice device_{nullptr};
    ShaderSource source_;
    WGPUShaderModule module_{nullptr};
};

} // namespace lunar::gpu
