#include "lunar/gpu/device.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

namespace lunar::gpu {
namespace {

constexpr std::uint64_t kRequestTimeoutNs = 60ULL * 1'000'000'000ULL;

[[nodiscard]] std::string to_string(WGPUStringView view) {
    if (view.data == nullptr) {
        return {};
    }
    if (view.length == WGPU_STRLEN) {
        return std::string(view.data);
    }
    return std::string(view.data, view.length);
}

struct AdapterRequest {
    WGPUAdapter adapter{nullptr};
    WGPURequestAdapterStatus status{WGPURequestAdapterStatus_Error};
    std::string message;
};

struct DeviceRequest {
    WGPUDevice device{nullptr};
    WGPURequestDeviceStatus status{WGPURequestDeviceStatus_Error};
    std::string message;
};

void on_adapter_requested(
    WGPURequestAdapterStatus status,
    WGPUAdapter adapter,
    WGPUStringView message,
    void* userdata1,
    void* /*userdata2*/) {
    auto* request = static_cast<AdapterRequest*>(userdata1);
    request->status = status;
    request->adapter = adapter;
    request->message = to_string(message);
}

void on_device_requested(
    WGPURequestDeviceStatus status,
    WGPUDevice device,
    WGPUStringView message,
    void* userdata1,
    void* /*userdata2*/) {
    auto* request = static_cast<DeviceRequest*>(userdata1);
    request->status = status;
    request->device = device;
    request->message = to_string(message);
}

void on_device_lost(
    WGPUDevice const* /*device*/,
    WGPUDeviceLostReason reason,
    WGPUStringView message,
    void* /*userdata1*/,
    void* /*userdata2*/) {
    if (reason != WGPUDeviceLostReason_Destroyed) {
        const std::string text = to_string(message);
        std::fprintf(stderr, "Dawn device lost: %s\n", text.c_str());
    }
}

void on_uncaptured_error(
    WGPUDevice const* /*device*/,
    WGPUErrorType type,
    WGPUStringView message,
    void* /*userdata1*/,
    void* /*userdata2*/) {
    const std::string text = to_string(message);
    std::fprintf(
        stderr,
        "Dawn uncaptured error (%d): %s\n",
        static_cast<int>(type),
        text.c_str());
}

void on_dawn_log(
    WGPULoggingType /*type*/,
    WGPUStringView /*message*/,
    void* /*userdata1*/,
    void* /*userdata2*/) {
    // Validation errors are surfaced by on_uncaptured_error. Installing a
    // logging callback suppresses Dawn's "no callback set" warning.
}

[[nodiscard]] WGPUAdapter request_adapter(WGPUInstance instance, WGPUBackendType backend) {
    WGPURequestAdapterOptions options = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    options.backendType = backend;
    options.featureLevel = WGPUFeatureLevel_Core;
    options.forceFallbackAdapter = false;

    AdapterRequest request;
    WGPURequestAdapterCallbackInfo callback = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    callback.mode = WGPUCallbackMode_WaitAnyOnly;
    callback.callback = on_adapter_requested;
    callback.userdata1 = &request;

    const WGPUFuture future = wgpuInstanceRequestAdapter(instance, &options, callback);
    WGPUFutureWaitInfo wait = WGPU_FUTURE_WAIT_INFO_INIT;
    wait.future = future;
    const WGPUWaitStatus wait_status = wgpuInstanceWaitAny(instance, 1, &wait, kRequestTimeoutNs);
    if (wait_status != WGPUWaitStatus_Success || wait.completed == 0) {
        throw std::runtime_error(
            "Dawn adapter request wait failed (status=" + std::to_string(static_cast<int>(wait_status))
            + ", completed=" + std::to_string(wait.completed) + ")");
    }
    if (request.status != WGPURequestAdapterStatus_Success || request.adapter == nullptr) {
        throw std::runtime_error(
            request.message.empty() ? "Dawn adapter request failed" : request.message);
    }
    return request.adapter;
}

[[nodiscard]] WGPUDevice request_device(WGPUInstance instance, WGPUAdapter adapter) {
    WGPUDeviceDescriptor descriptor = WGPU_DEVICE_DESCRIPTOR_INIT;
    descriptor.label = WGPUStringView{"Lunar Headless Device", WGPU_STRLEN};
    descriptor.deviceLostCallbackInfo.mode = WGPUCallbackMode_AllowProcessEvents;
    descriptor.deviceLostCallbackInfo.callback = on_device_lost;
    descriptor.uncapturedErrorCallbackInfo.callback = on_uncaptured_error;

    DeviceRequest request;
    WGPURequestDeviceCallbackInfo callback = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    callback.mode = WGPUCallbackMode_WaitAnyOnly;
    callback.callback = on_device_requested;
    callback.userdata1 = &request;

    const WGPUFuture future = wgpuAdapterRequestDevice(adapter, &descriptor, callback);
    WGPUFutureWaitInfo wait = WGPU_FUTURE_WAIT_INFO_INIT;
    wait.future = future;
    const WGPUWaitStatus wait_status = wgpuInstanceWaitAny(instance, 1, &wait, kRequestTimeoutNs);
    if (wait_status != WGPUWaitStatus_Success || wait.completed == 0) {
        throw std::runtime_error(
            "Dawn device request wait failed (status=" + std::to_string(static_cast<int>(wait_status))
            + ", completed=" + std::to_string(wait.completed) + ")");
    }
    if (request.status != WGPURequestDeviceStatus_Success || request.device == nullptr) {
        throw std::runtime_error(
            request.message.empty() ? "Dawn device request failed" : request.message);
    }
    return request.device;
}

} // namespace

GpuDevice::GpuDevice(
    WGPUInstance instance,
    WGPUAdapter adapter,
    WGPUDevice device,
    WGPUQueue queue,
    GpuDeviceInfo info)
    : instance_(instance),
      adapter_(adapter),
      device_(device),
      queue_(queue),
      info_(std::move(info)) {}

std::unique_ptr<GpuDevice> GpuDevice::create_headless(WGPUBackendType backend) {
    const WGPUInstanceFeatureName required_features[] = {
        WGPUInstanceFeatureName_TimedWaitAny,
    };
    WGPUInstanceDescriptor instance_descriptor = WGPU_INSTANCE_DESCRIPTOR_INIT;
    instance_descriptor.requiredFeatureCount = 1;
    instance_descriptor.requiredFeatures = required_features;
    WGPUInstance instance = wgpuCreateInstance(&instance_descriptor);
    if (instance == nullptr) {
        throw std::runtime_error("failed to create Dawn instance");
    }

    WGPUAdapter adapter = nullptr;
    try {
        adapter = request_adapter(instance, backend);
    } catch (...) {
        wgpuInstanceRelease(instance);
        throw;
    }

    WGPUAdapterInfo raw_info = WGPU_ADAPTER_INFO_INIT;
    GpuDeviceInfo info;
    if (wgpuAdapterGetInfo(adapter, &raw_info) == WGPUStatus_Success) {
        info.vendor = to_string(raw_info.vendor);
        info.architecture = to_string(raw_info.architecture);
        info.device = to_string(raw_info.device);
        info.description = to_string(raw_info.description);
        info.backend = raw_info.backendType;
        info.adapter_type = raw_info.adapterType;
        info.fallback = raw_info.adapterType == WGPUAdapterType_CPU;
        info.vendor_id = raw_info.vendorID;
        info.device_id = raw_info.deviceID;
        wgpuAdapterInfoFreeMembers(raw_info);
    } else if (backend != WGPUBackendType_Undefined) {
        info.backend = backend;
    }

    WGPUDevice device = nullptr;
    try {
        device = request_device(instance, adapter);
    } catch (...) {
        wgpuAdapterRelease(adapter);
        wgpuInstanceRelease(instance);
        throw;
    }

    WGPUQueue queue = wgpuDeviceGetQueue(device);
    if (queue == nullptr) {
        wgpuDeviceRelease(device);
        wgpuAdapterRelease(adapter);
        wgpuInstanceRelease(instance);
        throw std::runtime_error("Dawn device did not provide a default queue");
    }

    WGPULoggingCallbackInfo logging = WGPU_LOGGING_CALLBACK_INFO_INIT;
    logging.callback = on_dawn_log;
    wgpuDeviceSetLoggingCallback(device, logging);

    return std::unique_ptr<GpuDevice>(
        new GpuDevice(instance, adapter, device, queue, std::move(info)));
}

GpuDevice::~GpuDevice() {
    if (queue_ != nullptr) {
        wgpuQueueRelease(queue_);
    }
    if (device_ != nullptr) {
        wgpuDeviceRelease(device_);
    }
    if (adapter_ != nullptr) {
        wgpuAdapterRelease(adapter_);
    }
    if (instance_ != nullptr) {
        wgpuInstanceRelease(instance_);
    }
}

WGPUInstance GpuDevice::instance() const noexcept {
    return instance_;
}

WGPUAdapter GpuDevice::adapter() const noexcept {
    return adapter_;
}

WGPUDevice GpuDevice::device() const noexcept {
    return device_;
}

WGPUQueue GpuDevice::queue() const noexcept {
    return queue_;
}

const GpuDeviceInfo& GpuDevice::info() const noexcept {
    return info_;
}

void GpuDevice::poll_events() const noexcept {
    if (instance_ != nullptr) {
        wgpuInstanceProcessEvents(instance_);
    }
}

} // namespace lunar::gpu
