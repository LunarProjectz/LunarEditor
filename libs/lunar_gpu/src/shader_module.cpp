#include "lunar/gpu/shader_module.hpp"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>

namespace lunar::gpu {
namespace {

constexpr std::uint64_t kCompilationTimeoutNs = 60ULL * 1'000'000'000ULL;

[[nodiscard]] std::string to_string(WGPUStringView view) {
    if (view.data == nullptr) {
        return {};
    }
    if (view.length == WGPU_STRLEN) {
        return std::string(view.data);
    }
    return std::string(view.data, view.length);
}

struct CompilationResult {
    bool ready{false};
    bool has_error{false};
    std::string first_error;
};

void on_compilation_info(
    WGPUCompilationInfoRequestStatus status,
    WGPUCompilationInfo const* info,
    void* userdata1,
    void* /*userdata2*/) {
    auto* result = static_cast<CompilationResult*>(userdata1);
    if (status != WGPUCompilationInfoRequestStatus_Success || info == nullptr) {
        result->has_error = true;
        result->first_error = "shader compilation info unavailable";
        return;
    }
    result->ready = true;
    for (std::size_t index = 0; index < info->messageCount; ++index) {
        const WGPUCompilationMessage& message = info->messages[index];
        if (message.type == WGPUCompilationMessageType_Error) {
            result->has_error = true;
            if (result->first_error.empty()) {
                result->first_error = to_string(message.message);
            }
        }
    }
}

/// Creates a module and waits for Dawn's compilation info. The WebGPU API
/// returns a module even for invalid WGSL, so compilation messages are the
/// only reliable validation signal.
[[nodiscard]] WGPUShaderModule compile(
    WGPUInstance instance,
    WGPUDevice device,
    const std::string& source,
    const std::filesystem::path& path,
    std::string& error) {
    const std::string label = path.filename().string();
    WGPUShaderSourceWGSL wgsl = WGPU_SHADER_SOURCE_WGSL_INIT;
    wgsl.code = WGPUStringView{source.data(), source.size()};
    WGPUShaderModuleDescriptor descriptor = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    descriptor.nextInChain = &wgsl.chain;
    descriptor.label = WGPUStringView{label.c_str(), WGPU_STRLEN};

    WGPUShaderModule module = wgpuDeviceCreateShaderModule(device, &descriptor);
    if (module == nullptr) {
        error = "Dawn did not create the shader module";
        return nullptr;
    }

    CompilationResult result;
    WGPUCompilationInfoCallbackInfo callback = WGPU_COMPILATION_INFO_CALLBACK_INFO_INIT;
    callback.mode = WGPUCallbackMode_WaitAnyOnly;
    callback.callback = on_compilation_info;
    callback.userdata1 = &result;

    const WGPUFuture future = wgpuShaderModuleGetCompilationInfo(module, callback);
    WGPUFutureWaitInfo wait = WGPU_FUTURE_WAIT_INFO_INIT;
    wait.future = future;
    const WGPUWaitStatus wait_status = wgpuInstanceWaitAny(instance, 1, &wait, kCompilationTimeoutNs);
    if (wait_status != WGPUWaitStatus_Success || wait.completed == 0 || !result.ready) {
        wgpuShaderModuleRelease(module);
        error = "compilation info wait failed";
        return nullptr;
    }
    if (result.has_error) {
        wgpuShaderModuleRelease(module);
        error = result.first_error.empty() ? "WGSL compilation failed" : std::move(result.first_error);
        return nullptr;
    }
    return module;
}

} // namespace

ShaderModule::ShaderModule(
    WGPUInstance instance,
    WGPUDevice device,
    ShaderSource source,
    WGPUShaderModule module)
    : instance_(instance),
      device_(device),
      source_(std::move(source)),
      module_(module) {}

std::unique_ptr<ShaderModule> ShaderModule::create(
    WGPUInstance instance,
    WGPUDevice device,
    const std::filesystem::path& path) {
    if (instance == nullptr || device == nullptr) {
        throw std::invalid_argument("shader module requires a valid instance and device");
    }
    ShaderSource source = ShaderSource::from_file(path);
    std::string error;
    WGPUShaderModule module = compile(instance, device, source.snapshot(), path, error);
    if (module == nullptr) {
        throw std::runtime_error(
            "invalid WGSL shader " + path.string() + ": " + error);
    }
    return std::unique_ptr<ShaderModule>(
        new ShaderModule(instance, device, std::move(source), module));
}

ShaderModule::~ShaderModule() {
    if (module_ != nullptr) {
        wgpuShaderModuleRelease(module_);
    }
}

bool ShaderModule::reload_if_changed() {
    if (!source_.file_changed()) {
        return false;
    }

    ShaderFileSnapshot snapshot;
    try {
        snapshot = source_.read_snapshot();
    } catch (const std::exception&) {
        return false;
    }

    std::string error;
    WGPUShaderModule next = compile(
        instance_,
        device_,
        snapshot.source,
        source_.path(),
        error);
    if (next == nullptr) {
        return false;
    }

    source_.commit(std::move(snapshot));
    wgpuShaderModuleRelease(module_);
    module_ = next;
    return true;
}

WGPUShaderModule ShaderModule::get() const noexcept {
    return module_;
}

const ShaderSource& ShaderModule::source() const noexcept {
    return source_;
}

} // namespace lunar::gpu
