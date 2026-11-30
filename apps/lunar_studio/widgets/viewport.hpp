#pragma once

#include "lunar/gpu/viewport.hpp"
#include "../workspace/session.hpp"

#include <QImage>
#include <QPointF>
#include <QPointer>
#include <QString>
#include <QWidget>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

class QWindow;

struct ViewportStats {
    std::uint64_t presentedFrames{0};
    std::uint64_t failedFrames{0};
    double lastFrameMs{0.0};
    double totalFrameMs{0.0};
    double minFrameMs{0.0};
    double maxFrameMs{0.0};
    lunar::gpu::ViewportExtent lastPhysicalExtent{};
    bool lastPresented{false};
    bool nativeReady{false};
    bool fatalError{false};
    QString lastError;
};

class ViewportWidget final : public QWidget {
    Q_OBJECT

public:
    static constexpr std::uint32_t kChannelRed = 0x1U;
    static constexpr std::uint32_t kChannelGreen = 0x2U;
    static constexpr std::uint32_t kChannelBlue = 0x4U;
    static constexpr std::uint32_t kChannelAlpha = 0x8U;
    static constexpr std::uint32_t kChannelsRgb = kChannelRed | kChannelGreen | kChannelBlue;

    explicit ViewportWidget(StudioSession& session, QWidget* parent = nullptr);
    ~ViewportWidget() override;

    [[nodiscard]] static bool isOffscreenPlatform();

    [[nodiscard]] bool isNativeMode() const noexcept { return nativeMode_; }
    [[nodiscard]] bool isNativeReady() const noexcept { return nativeReady_; }
    [[nodiscard]] bool hasFatalError() const noexcept { return fatalError_; }
    [[nodiscard]] QString lastError() const { return lastError_; }

    [[nodiscard]] lunar::gpu::ViewportView view() const noexcept { return view_; }
    [[nodiscard]] lunar::gpu::ViewportExtent surfaceExtent() const noexcept { return surfaceExtent_; }
    [[nodiscard]] lunar::gpu::ViewportExtent compositionExtent() const noexcept;
    [[nodiscard]] double effectiveZoom() const noexcept;
    [[nodiscard]] std::uint32_t resolutionDivisor() const noexcept { return resolutionDivisor_; }
    [[nodiscard]] bool panToolActive() const noexcept { return panToolActive_; }
    [[nodiscard]] ViewportStats stats() const;

    void resetStats();
    void setZoom(double zoom);
    void zoomBy(double factor, std::optional<QPointF> anchor = std::nullopt);
    void setPan(double panX, double panY);
    void resetView();
    void setPanToolActive(bool active);
    void setCheckerboard(bool enabled);
    void setChannels(std::uint32_t channels);
    void setChannelEnabled(std::uint32_t bit, bool enabled);
    void setResolutionDivisor(std::uint32_t divisor);
    void requestFrame();
    void retryNative();

    QPaintEngine* paintEngine() const override;

signals:
    void viewChanged();
    void telemetryChanged(bool presented, double frameMs, std::uint32_t physicalWidth, std::uint32_t physicalHeight);
    void errorChanged(const QString& error, bool fatal);
    void nativeReadyChanged(bool ready);

protected:
    bool event(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    struct FrameRequest {
        std::uint64_t sequence{0};
        lunar::SceneSnapshotPtr comp;
        StudioSession::ProjectSnapshotPtr project;
        lunar::TimeTicks time{0};
        std::uint32_t resolutionDivisor{1};
        lunar::gpu::ViewportExtent surfaceExtent{};
        lunar::gpu::ViewportView view{};
    };

    void ensureNativeSurface();
    void syncSurfaceMetrics();
    void attachWindowFilters();
    void detachWindowFilters();
    void teardownNative();
    void workerMain(std::filesystem::path shaderDirectory);
    void scheduleTelemetryDispatch();
    void handleWorkerTelemetry();
    [[nodiscard]] std::uint32_t effectiveResolutionDivisor() const noexcept;
    void refreshOffscreenFallback();
    void paintOffscreenFallback();

    StudioSession& session_;
    lunar::EntityId demoCompId_{lunar::kInvalidEntityId};
    bool nativeMode_{true};
    bool creatingSurface_{false};
    bool nativeReady_{false};
    bool fatalError_{false};
    QString lastError_;

    // UI-thread owner of the native presentation surface. Always destroyed
    // AFTER worker_ has been joined (which destroys ViewportRenderer on worker_).
    std::unique_ptr<lunar::gpu::ViewportSurface> surface_;
    void* attachedNativeHandle_{nullptr};
    QPointer<QWindow> watchedWidgetWindow_;
    QPointer<QWindow> watchedTopWindow_;

    // Latest-frame mailbox consumed by worker_.
    std::mutex mailboxMutex_;
    std::condition_variable mailboxCv_;
    std::optional<FrameRequest> pendingRequest_;
    bool stopWorker_{false};
    std::uint64_t nextSequence_{0};
    std::thread worker_;

    // Worker-to-UI telemetry state.
    mutable std::mutex telemetryMutex_;
    ViewportStats stats_{};
    std::atomic<bool> telemetryDispatchPending_{false};

    // View & interaction state (UI thread).
    lunar::gpu::ViewportExtent surfaceExtent_{};
    lunar::gpu::ViewportView view_{};
    std::uint32_t resolutionDivisor_{0};
    bool panToolActive_{false};
    bool panning_{false};
    QPointF panLastPos_{};

    // Offscreen QPainter fallback state (strictly for QT_QPA_PLATFORM=offscreen H1 tests).
    QImage offscreenArtwork_;
    QImage offscreenDisplay_;
    unsigned offscreenVisibleMask_{0};
    std::uint32_t offscreenDisplayDivisor_{0};
    std::uint32_t offscreenDisplayChannels_{0xFFFFFFFFU};
    lunar::EntityId offscreenCompId_{lunar::kInvalidEntityId};
};
