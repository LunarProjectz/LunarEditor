#include "viewport.hpp"

#include "lunar/gpu/render_graph.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFont>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPlatformSurfaceEvent>
#include <QRadialGradient>
#include <QResizeEvent>
#include <QScreen>
#include <QShowEvent>
#include <QWheelEvent>
#include <QWindow>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <limits>
#include <string>
#include <utility>

#ifndef LUNAR_SHADER_DIR
#define LUNAR_SHADER_DIR "shaders"
#endif

namespace {

constexpr double kMinZoom = 0.05;
constexpr double kMaxZoom = 16.0;

std::filesystem::path resolveShaderDirectory()
{
    if (const char* env = std::getenv("LUNAR_SHADER_DIR"); env != nullptr && env[0] != '\0') {
        return std::filesystem::path(env);
    }
    std::error_code ec;
    const QDir appDir(QCoreApplication::applicationDirPath());
    for (const QString& rel : {QStringLiteral("../Resources/shaders"), QStringLiteral("shaders")}) {
        const std::filesystem::path bundled = QDir::cleanPath(appDir.filePath(rel)).toStdString();
        if (std::filesystem::is_directory(bundled, ec)) {
            return bundled;
        }
    }
    const std::filesystem::path configured(LUNAR_SHADER_DIR);
    if (std::filesystem::is_directory(configured, ec)) {
        return configured;
    }
    QDir dir(appDir);
    for (int depth = 0; depth < 6; ++depth) {
        const std::filesystem::path candidate = dir.filePath("shaders").toStdString();
        if (std::filesystem::is_directory(candidate, ec)) {
            return candidate;
        }
        if (!dir.cdUp()) {
            break;
        }
    }
    return configured;
}

enum OffscreenArtwork : unsigned {
    ArtSky = 1U << 0,
    ArtStars = 1U << 1,
    ArtDisc = 1U << 2,
    ArtRim = 1U << 3,
    ArtTitle = 1U << 4,
    ArtRig = 1U << 5,
};

QImage drawOffscreenComposition(unsigned visible)
{
    QImage image(960, 540, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPointF moon(480, 224);

    if (visible & ArtSky) {
        QRadialGradient sky(moon, 540);
        sky.setColorAt(0.0, QColor("#18323c"));
        sky.setColorAt(0.42, QColor("#0d1724"));
        sky.setColorAt(1.0, QColor("#060910"));
        painter.fillRect(image.rect(), sky);
    }

    if (visible & ArtStars) {
        constexpr std::array<std::array<int, 4>, 14> stars{{
            {88, 68, 2, 190}, {162, 124, 1, 130}, {234, 58, 2, 220},
            {306, 109, 1, 160}, {663, 81, 2, 210}, {742, 64, 1, 150},
            {826, 128, 2, 230}, {877, 82, 1, 160}, {122, 256, 2, 185},
            {193, 327, 1, 140}, {773, 274, 2, 175}, {846, 342, 1, 155},
            {142, 458, 2, 170}, {814, 456, 2, 195},
        }};
        painter.setPen(Qt::NoPen);
        for (const auto& s : stars) {
            painter.setBrush(QColor(186, 232, 238, s[3]));
            painter.drawEllipse(QPointF(s[0], s[1]), s[2], s[2]);
        }
    }

    if (visible & ArtDisc) {
        painter.save();
        painter.translate(moon);
        painter.rotate(-14.0);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(115, 200, 196, 138), 2.5));
        painter.drawEllipse(QRectF(-275, -54, 550, 108));
        painter.restore();

        QLinearGradient surface(408, 158, 533, 334);
        surface.setColorAt(0, QColor("#1e404a"));
        surface.setColorAt(1, QColor("#080d15"));
        painter.setBrush(surface);
        painter.setPen(QPen(QColor("#649a9e"), 1));
        painter.drawEllipse(moon, 109, 109);
    }

    if (visible & ArtRim) {
        const QRectF rim(moon.x() - 109, moon.y() - 109, 218, 218);
        painter.setBrush(Qt::NoBrush);
        for (int band = 8; band > 0; --band) {
            painter.setPen(QPen(QColor(119, 242, 225, 16), band * 2.0));
            painter.drawArc(rim, 42 * 16, 143 * 16);
        }
        painter.setPen(QPen(QColor("#c8fff3"), 2.5));
        painter.drawArc(rim, 43 * 16, 138 * 16);
    }

    if (visible & ArtTitle) {
        painter.setPen(QPen(QColor(117, 186, 188, 52), 1));
        painter.drawLine(96, 392, 864, 392);
        painter.drawLine(480, 382, 480, 403);
        QFont title("Avenir Next");
        title.setPixelSize(43);
        title.setWeight(QFont::DemiBold);
        title.setLetterSpacing(QFont::AbsoluteSpacing, 12);
        painter.setFont(title);
        painter.setPen(QColor("#dcf2f1"));
        painter.drawText(QRect(0, 419, 960, 60), Qt::AlignCenter, "PENUMBRA");
    }

    if (visible & ArtRig) {
        painter.fillRect(image.rect(), QColor("#090d15"));
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor("#77f2e1"), 4));
        painter.drawEllipse(QPointF(480, 270), 152, 152);
    }

    return image;
}

QImage applyChannelMask(const QImage& source, std::uint32_t channels)
{
    if (source.isNull() || channels == 0xFU) {
        return source;
    }
    QImage out = source.convertToFormat(QImage::Format_ARGB32);
    const bool showR = (channels & ViewportWidget::kChannelRed) != 0U;
    const bool showG = (channels & ViewportWidget::kChannelGreen) != 0U;
    const bool showB = (channels & ViewportWidget::kChannelBlue) != 0U;
    const bool showA = (channels & ViewportWidget::kChannelAlpha) != 0U;
    const int rgbCount = static_cast<int>(showR) + static_cast<int>(showG) + static_cast<int>(showB);

    for (int y = 0; y < out.height(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < out.width(); ++x) {
            const QRgb px = row[x];
            const int r = qRed(px);
            const int g = qGreen(px);
            const int b = qBlue(px);
            const int a = qAlpha(px);

            if (channels == 0U) {
                row[x] = qRgba(0, 0, 0, 255);
            } else if (showA && rgbCount == 0) {
                row[x] = qRgba(a, a, a, 255);
            } else {
                const int mr = showR ? r : 0;
                const int mg = showG ? g : 0;
                const int mb = showB ? b : 0;
                const int ma = showA ? a : 255;
                row[x] = qRgba(mr, mg, mb, ma);
            }
        }
    }
    return out;
}

} // namespace

bool ViewportWidget::isOffscreenPlatform()
{
    const QString platform = QGuiApplication::platformName().toLower();
    return platform == "offscreen" || platform == "minimal" || platform == "minimalegl";
}

ViewportWidget::ViewportWidget(StudioSession& session, QWidget* parent)
    : QWidget(parent),
      session_(session),
      demoCompId_(session.snapshot() ? session.snapshot()->id : lunar::kInvalidEntityId),
      nativeMode_(!isOffscreenPlatform())
{
    setObjectName("viewport-surface");
    setMinimumSize(290, 190);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAccessibleName("Composition preview");

    if (nativeMode_) {
        setAttribute(Qt::WA_NativeWindow, true);
        setAttribute(Qt::WA_PaintOnScreen, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_OpaquePaintEvent, true);
        setAutoFillBackground(false);
    }

    connect(&session_, &StudioSession::sceneChanged, this, [this] {
        if (const auto comp = session_.snapshot()) {
            setAccessibleName(QString::fromStdString(comp->name) + " composition preview");
        }
        requestFrame();
        emit viewChanged();
    });
    connect(&session_, &StudioSession::timeChanged, this, &ViewportWidget::requestFrame);

    if (const auto comp = session_.snapshot()) {
        setAccessibleName(QString::fromStdString(comp->name) + " composition preview");
    }
    if (!nativeMode_) {
        refreshOffscreenFallback();
    }
}

ViewportWidget::~ViewportWidget()
{
    teardownNative();
}

QPaintEngine* ViewportWidget::paintEngine() const
{
    return nativeMode_ ? nullptr : QWidget::paintEngine();
}

lunar::gpu::ViewportExtent ViewportWidget::compositionExtent() const noexcept
{
    const auto comp = session_.snapshot();
    if (!comp || comp->width <= 0 || comp->height <= 0) {
        return {};
    }
    return {
        static_cast<std::uint32_t>(comp->width),
        static_cast<std::uint32_t>(comp->height),
    };
}

double ViewportWidget::effectiveZoom() const noexcept
{
    const auto compExtent = compositionExtent();
    if (compExtent.width == 0U || compExtent.height == 0U) {
        return view_.zoom > 0.0 ? view_.zoom : 1.0;
    }
    const double dpr = std::max(0.1, devicePixelRatioF());
    lunar::gpu::ViewportExtent surface = surfaceExtent_;
    if (!nativeMode_ || surface.width == 0U || surface.height == 0U) {
        surface.width = static_cast<std::uint32_t>(std::max(1, qRound(width() * dpr)));
        surface.height = static_cast<std::uint32_t>(std::max(1, qRound(height() * dpr)));
    }
    auto view = view_;
    view.device_pixel_ratio = dpr;
    return lunar::gpu::viewport_zoom(surface, compExtent, view);
}

ViewportStats ViewportWidget::stats() const
{
    std::scoped_lock lock(telemetryMutex_);
    return stats_;
}

void ViewportWidget::resetStats()
{
    std::scoped_lock lock(telemetryMutex_);
    stats_.presentedFrames = 0;
    stats_.failedFrames = 0;
    stats_.lastFrameMs = 0.0;
    stats_.totalFrameMs = 0.0;
    stats_.minFrameMs = 0.0;
    stats_.maxFrameMs = 0.0;
    stats_.lastPresented = false;
}

void ViewportWidget::setZoom(double zoom)
{
    const double clamped = zoom <= 0.0 ? 0.0 : std::clamp(zoom, kMinZoom, kMaxZoom);
    if (std::abs(view_.zoom - clamped) < 1.0e-6) {
        return;
    }
    view_.zoom = clamped;
    if (clamped == 0.0) {
        view_.pan_x = 0.0;
        view_.pan_y = 0.0;
    }
    emit viewChanged();
    requestFrame();
}

void ViewportWidget::zoomBy(double factor, std::optional<QPointF> anchor)
{
    if (!std::isfinite(factor) || factor <= 0.0) {
        return;
    }
    const double oldZoom = std::max(kMinZoom, effectiveZoom());
    const double nextZoom = std::clamp(oldZoom * factor, kMinZoom, kMaxZoom);
    if (anchor.has_value()) {
        const QPointF center(width() * 0.5, height() * 0.5);
        const QPointF offset = *anchor - center;
        const double ratio = nextZoom / oldZoom;
        view_.pan_x = offset.x() - (offset.x() - view_.pan_x) * ratio;
        view_.pan_y = offset.y() - (offset.y() - view_.pan_y) * ratio;
    }
    view_.zoom = nextZoom;
    emit viewChanged();
    requestFrame();
}

void ViewportWidget::setPan(double panX, double panY)
{
    if (!std::isfinite(panX) || !std::isfinite(panY)) {
        return;
    }
    if (std::abs(view_.pan_x - panX) < 1.0e-4 && std::abs(view_.pan_y - panY) < 1.0e-4) {
        return;
    }
    view_.pan_x = panX;
    view_.pan_y = panY;
    emit viewChanged();
    requestFrame();
}

void ViewportWidget::resetView()
{
    view_.zoom = 0.0;
    view_.pan_x = 0.0;
    view_.pan_y = 0.0;
    emit viewChanged();
    requestFrame();
}

void ViewportWidget::setPanToolActive(bool active)
{
    if (panToolActive_ == active) {
        return;
    }
    panToolActive_ = active;
    setCursor(panToolActive_ ? Qt::OpenHandCursor : Qt::ArrowCursor);
    emit viewChanged();
}

void ViewportWidget::setCheckerboard(bool enabled)
{
    if (view_.checkerboard == enabled) {
        return;
    }
    view_.checkerboard = enabled;
    emit viewChanged();
    requestFrame();
}

void ViewportWidget::setChannels(std::uint32_t channels)
{
    const std::uint32_t masked = channels & 0xFU;
    if (view_.channels == masked) {
        return;
    }
    view_.channels = masked;
    emit viewChanged();
    requestFrame();
}

void ViewportWidget::setChannelEnabled(std::uint32_t bit, bool enabled)
{
    const std::uint32_t next = enabled ? (view_.channels | (bit & 0xFU))
                                       : (view_.channels & ~(bit & 0xFU));
    setChannels(next);
}

std::uint32_t ViewportWidget::effectiveResolutionDivisor() const noexcept
{
    if (resolutionDivisor_ != 0)
        return resolutionDivisor_;
    const double ratio = effectiveZoom() * devicePixelRatioF();
    return ratio <= 0.25 ? 4 : ratio <= 0.5 ? 2 : 1;
}

void ViewportWidget::setResolutionDivisor(std::uint32_t divisor)
{
    const std::uint32_t clamped = divisor == 0 || divisor == 2 || divisor == 4 ? divisor : 1U;
    if (resolutionDivisor_ == clamped) {
        return;
    }
    resolutionDivisor_ = clamped;
    emit viewChanged();
    requestFrame();
}

void ViewportWidget::retryNative()
{
    if (!nativeMode_) {
        return;
    }
    teardownNative();
    fatalError_ = false;
    lastError_.clear();
    {
        std::scoped_lock lock(telemetryMutex_);
        stats_.fatalError = false;
        stats_.lastError.clear();
    }
    emit errorChanged({}, false);
    ensureNativeSurface();
    syncSurfaceMetrics();
    requestFrame();
}

void ViewportWidget::requestFrame()
{
    if (!nativeMode_) {
        refreshOffscreenFallback();
        update();
        return;
    }

    if (fatalError_ || !surface_ || !worker_.joinable()) {
        return;
    }

    const auto comp = session_.snapshot();
    const auto project = session_.projectSnapshot();
    if (!comp || !project || surfaceExtent_.width == 0U || surfaceExtent_.height == 0U) {
        return;
    }

    FrameRequest req;
    req.comp = comp;
    req.project = project;
    req.time = session_.playhead();
    req.resolutionDivisor = effectiveResolutionDivisor();
    req.surfaceExtent = surfaceExtent_;
    req.view = view_;
    req.view.device_pixel_ratio = std::max(0.1, devicePixelRatioF());

    {
        std::scoped_lock lock(mailboxMutex_);
        req.sequence = ++nextSequence_;
        pendingRequest_ = std::move(req);
    }
    mailboxCv_.notify_one();
}

bool ViewportWidget::event(QEvent* event)
{
    switch (event->type()) {
    case QEvent::DevicePixelRatioChange:
        syncSurfaceMetrics();
        requestFrame();
        break;
    case QEvent::ParentAboutToChange:
        if (nativeMode_) {
            teardownNative();
        }
        break;
    case QEvent::ParentChange:
        if (nativeMode_ && isVisible()) {
            ensureNativeSurface();
            syncSurfaceMetrics();
            requestFrame();
        }
        break;
    case QEvent::WinIdChange:
        if (nativeMode_ && !creatingSurface_) {
            void* currentHandle = reinterpret_cast<void*>(internalWinId());
            if (surface_ && currentHandle != attachedNativeHandle_) {
                teardownNative();
            }
            if (!surface_ && isVisible() && currentHandle != nullptr) {
                ensureNativeSurface();
                syncSurfaceMetrics();
                requestFrame();
            }
        }
        break;
    default:
        break;
    }
    return QWidget::event(event);
}

bool ViewportWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (nativeMode_
        && (watched == watchedWidgetWindow_.data() || watched == watchedTopWindow_.data())
        && event->type() == QEvent::PlatformSurface) {
        const auto* surfaceEvent = static_cast<const QPlatformSurfaceEvent*>(event);
        if (surfaceEvent->surfaceEventType() == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed) {
            teardownNative();
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ViewportWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (nativeMode_) {
        ensureNativeSurface();
        syncSurfaceMetrics();
        requestFrame();
    } else {
        syncSurfaceMetrics();
        refreshOffscreenFallback();
        update();
    }
}

void ViewportWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (nativeMode_) {
        ensureNativeSurface();
        syncSurfaceMetrics();
        requestFrame();
    } else {
        syncSurfaceMetrics();
        emit viewChanged();
        update();
    }
}

void ViewportWidget::paintEvent(QPaintEvent* event)
{
    if (nativeMode_) {
        // Native Dawn swapchain owns presentation directly; never paint QPainter fallback here.
        Q_UNUSED(event);
        requestFrame();
        return;
    }
    Q_UNUSED(event);
    paintOffscreenFallback();
}

void ViewportWidget::mousePressEvent(QMouseEvent* event)
{
    setFocus(Qt::MouseFocusReason);
    const bool startPan = event->button() == Qt::MiddleButton
        || (event->button() == Qt::LeftButton
            && (panToolActive_ || (event->modifiers() & Qt::AltModifier)));
    if (startPan) {
        panning_ = true;
        panLastPos_ = event->position();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void ViewportWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (panning_) {
        const QPointF delta = event->position() - panLastPos_;
        panLastPos_ = event->position();
        setPan(view_.pan_x + delta.x(), view_.pan_y + delta.y());
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void ViewportWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (panning_ && (event->button() == Qt::MiddleButton || event->button() == Qt::LeftButton)) {
        panning_ = false;
        setCursor(panToolActive_ ? Qt::OpenHandCursor : Qt::ArrowCursor);
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void ViewportWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::MiddleButton) {
        resetView();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void ViewportWidget::wheelEvent(QWheelEvent* event)
{
    const QPoint angle = event->angleDelta();
    if (angle.y() == 0) {
        QWidget::wheelEvent(event);
        return;
    }
    const double steps = static_cast<double>(angle.y()) / 120.0;
    const double factor = std::pow(1.15, steps);
    zoomBy(factor, event->position());
    event->accept();
}

void ViewportWidget::ensureNativeSurface()
{
    if (!nativeMode_ || fatalError_ || (surface_ && worker_.joinable())) {
        return;
    }
    if (!isVisible() || width() <= 0 || height() <= 0) {
        return;
    }

    creatingSurface_ = true;
    const WId wid = winId();
    creatingSurface_ = false;
    if (wid == 0) {
        return;
    }

    void* nativeHandle = reinterpret_cast<void*>(wid);
    try {
        surface_ = lunar::gpu::ViewportSurface::create(nativeHandle);
        if (!surface_) {
            throw std::runtime_error("ViewportSurface::create returned null");
        }
    } catch (const std::exception& ex) {
        fatalError_ = true;
        lastError_ = QString("Native GPU surface creation failed: %1").arg(QString::fromUtf8(ex.what()));
        qCritical("%s", qPrintable(lastError_));
        {
            std::scoped_lock lock(telemetryMutex_);
            stats_.fatalError = true;
            stats_.nativeReady = false;
            stats_.lastError = lastError_;
        }
        emit errorChanged(lastError_, true);
        return;
    } catch (...) {
        fatalError_ = true;
        lastError_ = QStringLiteral("Native GPU surface creation failed with an unknown error.");
        qCritical("%s", qPrintable(lastError_));
        {
            std::scoped_lock lock(telemetryMutex_);
            stats_.fatalError = true;
            stats_.nativeReady = false;
            stats_.lastError = lastError_;
        }
        emit errorChanged(lastError_, true);
        return;
    }

    attachedNativeHandle_ = nativeHandle;
    attachWindowFilters();
    syncSurfaceMetrics();

    {
        std::scoped_lock lock(mailboxMutex_);
        stopWorker_ = false;
        pendingRequest_.reset();
    }
    worker_ = std::thread(&ViewportWidget::workerMain, this, resolveShaderDirectory());
}

void ViewportWidget::syncSurfaceMetrics()
{
    const double dpr = std::max(0.1, devicePixelRatioF());
    view_.device_pixel_ratio = dpr;

    lunar::gpu::ViewportExtent nextExtent{};
    if (width() > 0 && height() > 0) {
        if (nativeMode_ && surface_) {
            nextExtent = surface_->resize(static_cast<double>(width()), static_cast<double>(height()), dpr);
        } else {
            nextExtent.width = static_cast<std::uint32_t>(std::max(1, qRound(width() * dpr)));
            nextExtent.height = static_cast<std::uint32_t>(std::max(1, qRound(height() * dpr)));
        }
    }

    if (nextExtent != surfaceExtent_) {
        surfaceExtent_ = nextExtent;
        emit viewChanged();
    }
}

void ViewportWidget::attachWindowFilters()
{
    detachWindowFilters();
    watchedWidgetWindow_ = windowHandle();
    watchedTopWindow_ = window() ? window()->windowHandle() : nullptr;

    if (watchedWidgetWindow_) {
        watchedWidgetWindow_->installEventFilter(this);
        connect(watchedWidgetWindow_, &QWindow::screenChanged, this, [this](QScreen*) {
            syncSurfaceMetrics();
            requestFrame();
        });
    }
    if (watchedTopWindow_ && watchedTopWindow_ != watchedWidgetWindow_) {
        watchedTopWindow_->installEventFilter(this);
        connect(watchedTopWindow_, &QWindow::screenChanged, this, [this](QScreen*) {
            syncSurfaceMetrics();
            requestFrame();
        });
    }
}

void ViewportWidget::detachWindowFilters()
{
    if (watchedWidgetWindow_) {
        watchedWidgetWindow_->removeEventFilter(this);
        disconnect(watchedWidgetWindow_, nullptr, this, nullptr);
        watchedWidgetWindow_.clear();
    }
    if (watchedTopWindow_) {
        watchedTopWindow_->removeEventFilter(this);
        disconnect(watchedTopWindow_, nullptr, this, nullptr);
        watchedTopWindow_.clear();
    }
}

void ViewportWidget::teardownNative()
{
    detachWindowFilters();
    if (worker_.joinable()) {
        {
            std::scoped_lock lock(mailboxMutex_);
            stopWorker_ = true;
            pendingRequest_.reset();
        }
        mailboxCv_.notify_all();
        worker_.join();
    }
    // ViewportRenderer has been destroyed on worker_; now safe to release ViewportSurface.
    surface_.reset();
    attachedNativeHandle_ = nullptr;
    if (nativeReady_) {
        nativeReady_ = false;
        {
            std::scoped_lock lock(telemetryMutex_);
            stats_.nativeReady = false;
        }
        emit nativeReadyChanged(false);
    }
}

void ViewportWidget::workerMain(std::filesystem::path shaderDirectory)
{
    std::unique_ptr<lunar::gpu::ViewportRenderer> renderer;
    try {
        renderer = lunar::gpu::ViewportRenderer::create(*surface_, std::move(shaderDirectory));
        if (!renderer) {
            throw std::runtime_error("ViewportRenderer::create returned null");
        }
    } catch (const std::exception& ex) {
        const QString message = QString("Native GPU renderer initialization failed: %1")
                                    .arg(QString::fromUtf8(ex.what()));
        qCritical("%s", qPrintable(message));
        {
            std::scoped_lock lock(telemetryMutex_);
            stats_.fatalError = true;
            stats_.nativeReady = false;
            stats_.lastError = message;
        }
        scheduleTelemetryDispatch();
        return;
    } catch (...) {
        const QString message = QStringLiteral("Native GPU renderer initialization failed with an unknown error.");
        qCritical("%s", qPrintable(message));
        {
            std::scoped_lock lock(telemetryMutex_);
            stats_.fatalError = true;
            stats_.nativeReady = false;
            stats_.lastError = message;
        }
        scheduleTelemetryDispatch();
        return;
    }

    {
        std::scoped_lock lock(telemetryMutex_);
        stats_.nativeReady = true;
        stats_.fatalError = false;
        stats_.lastError.clear();
    }
    scheduleTelemetryDispatch();

    for (;;) {
        FrameRequest req;
        {
            std::unique_lock lock(mailboxMutex_);
            mailboxCv_.wait(lock, [this] { return stopWorker_ || pendingRequest_.has_value(); });
            if (stopWorker_) {
                break;
            }
            req = std::move(*pendingRequest_);
            pendingRequest_.reset();
        }

        if (!req.comp || !req.project || req.surfaceExtent.width == 0U || req.surfaceExtent.height == 0U
            || req.comp->width <= 0 || req.comp->height <= 0) {
            continue;
        }

        try {
            const auto fullW = static_cast<std::uint32_t>(req.comp->width);
            const auto fullH = static_cast<std::uint32_t>(req.comp->height);
            const auto div = std::max<std::uint32_t>(1U, req.resolutionDivisor);

            lunar::gpu::RenderConfig config;
            config.width = std::max<std::uint32_t>(1U, fullW / div);
            config.height = std::max<std::uint32_t>(1U, fullH / div);
            config.precision = lunar::gpu::Precision::Half;
            config.include_display_transform = true;
            config.cull_dead_nodes = true;
            config.fuse_pixel_ops = true;

            lunar::gpu::RenderContext context;
            context.project = req.project.get();

            const lunar::gpu::RenderGraph graph = lunar::gpu::compile_render_graph(
                *req.comp, req.time, config, context);

            const lunar::gpu::ViewportExtent compExtent{fullW, fullH};
            const lunar::gpu::ViewportFrame frame = renderer->present(
                graph, req.surfaceExtent, compExtent, req.view);

            {
                std::scoped_lock lock(telemetryMutex_);
                stats_.lastPresented = frame.presented;
                stats_.lastFrameMs = frame.frame_ms;
                stats_.lastPhysicalExtent = req.surfaceExtent;
                if (frame.presented) {
                    if (stats_.presentedFrames == 0) {
                        stats_.minFrameMs = frame.frame_ms;
                        stats_.maxFrameMs = frame.frame_ms;
                    } else {
                        stats_.minFrameMs = std::min(stats_.minFrameMs, frame.frame_ms);
                        stats_.maxFrameMs = std::max(stats_.maxFrameMs, frame.frame_ms);
                    }
                    stats_.presentedFrames += 1;
                    stats_.totalFrameMs += frame.frame_ms;
                    stats_.lastError.clear();
                } else {
                    stats_.failedFrames += 1;
                }
            }
        } catch (const std::exception& ex) {
            const QString message = QString("Viewport render error: %1").arg(QString::fromUtf8(ex.what()));
            qWarning("%s", qPrintable(message));
            {
                std::scoped_lock lock(telemetryMutex_);
                stats_.failedFrames += 1;
                stats_.lastPresented = false;
                stats_.lastError = message;
            }
        } catch (...) {
            const QString message = QStringLiteral("Viewport render error: unknown exception.");
            qWarning("%s", qPrintable(message));
            {
                std::scoped_lock lock(telemetryMutex_);
                stats_.failedFrames += 1;
                stats_.lastPresented = false;
                stats_.lastError = message;
            }
        }

        scheduleTelemetryDispatch();
    }

    // Explicitly destroy ViewportRenderer before worker thread exits.
    renderer.reset();
}

void ViewportWidget::scheduleTelemetryDispatch()
{
    if (!telemetryDispatchPending_.exchange(true, std::memory_order_acq_rel)) {
        QMetaObject::invokeMethod(
            this,
            [this] { handleWorkerTelemetry(); },
            Qt::QueuedConnection);
    }
}

void ViewportWidget::handleWorkerTelemetry()
{
    telemetryDispatchPending_.store(false, std::memory_order_release);

    ViewportStats snapshot;
    {
        std::scoped_lock lock(telemetryMutex_);
        snapshot = stats_;
    }

    if (snapshot.nativeReady != nativeReady_) {
        nativeReady_ = snapshot.nativeReady;
        emit nativeReadyChanged(nativeReady_);
    }

    if (snapshot.fatalError != fatalError_ || snapshot.lastError != lastError_) {
        fatalError_ = snapshot.fatalError;
        lastError_ = snapshot.lastError;
        emit errorChanged(lastError_, fatalError_);
    }

    emit telemetryChanged(
        snapshot.lastPresented,
        snapshot.lastFrameMs,
        snapshot.lastPhysicalExtent.width,
        snapshot.lastPhysicalExtent.height);
}

void ViewportWidget::refreshOffscreenFallback()
{
    const auto comp = session_.snapshot();
    if (!comp) {
        return;
    }
    unsigned visible = 0U;
    const auto time = session_.playhead();
    if (comp->id == demoCompId_) {
        constexpr std::array artwork{
            std::pair{"Deep Sky", ArtSky},
            std::pair{"Star Field", ArtStars},
            std::pair{"Lunar Disc", ArtDisc},
            std::pair{"Eclipse Rim", ArtRim},
            std::pair{"Title", ArtTitle},
        };
        for (const auto& layer : comp->layers) {
            if (!layer.enabled || time < layer.in_point || time >= layer.out_point) {
                continue;
            }
            const auto item = std::ranges::find_if(
                artwork, [&layer](auto entry) { return layer.name == entry.first; });
            if (item != artwork.end()) {
                visible |= item->second;
            }
        }
    } else if (!comp->layers.empty()) {
        for (const auto& layer : comp->layers) {
            if (layer.enabled && time >= layer.in_point && time < layer.out_point) {
                visible |= ArtRig;
                break;
            }
        }
    }

    const bool artworkDirty = (visible != offscreenVisibleMask_) || (comp->id != offscreenCompId_);
    if (artworkDirty) {
        offscreenVisibleMask_ = visible;
        offscreenCompId_ = comp->id;
        offscreenArtwork_ = visible != 0U ? drawOffscreenComposition(visible) : QImage{};
    }

    const auto divisor = effectiveResolutionDivisor();
    if (artworkDirty
        || offscreenDisplayDivisor_ != divisor
        || offscreenDisplayChannels_ != view_.channels) {
        offscreenDisplayDivisor_ = divisor;
        offscreenDisplayChannels_ = view_.channels;
        if (offscreenArtwork_.isNull()) {
            offscreenDisplay_ = QImage{};
        } else {
            const QSize scaledSize(
                std::max(1, offscreenArtwork_.width() / static_cast<int>(divisor)),
                std::max(1, offscreenArtwork_.height() / static_cast<int>(divisor)));
            QImage scaled = offscreenArtwork_.scaled(
                scaledSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            offscreenDisplay_ = applyChannelMask(scaled, view_.channels);
        }
    }
}

void ViewportWidget::paintOffscreenFallback()
{
    QPainter painter(this);
    painter.fillRect(rect(), QColor("#101217"));

    const auto compExtent = compositionExtent();
    if (compExtent.width == 0U || compExtent.height == 0U) {
        return;
    }

    const double zoom = effectiveZoom();
    const double frameW = static_cast<double>(compExtent.width) * zoom;
    const double frameH = static_cast<double>(compExtent.height) * zoom;
    const QPointF center(width() * 0.5 + view_.pan_x, height() * 0.5 + view_.pan_y);
    const QRectF boundsF(center.x() - frameW * 0.5, center.y() - frameH * 0.5, frameW, frameH);
    const QRect bounds = boundsF.toAlignedRect();
    const QRect visible = bounds.intersected(rect());

    if (!visible.isEmpty()) {
        painter.fillRect(visible, QColor("#171a20"));
        if (view_.checkerboard) {
            constexpr int tile = 12;
            for (int y = visible.top(); y <= visible.bottom(); y += tile) {
                for (int x = visible.left(); x <= visible.right(); x += tile) {
                    if (((x - visible.left()) / tile + (y - visible.top()) / tile) % 2 == 0) {
                        painter.fillRect(QRect(x, y, tile, tile).intersected(visible), QColor("#242933"));
                    }
                }
            }
        }
        if (!offscreenDisplay_.isNull()) {
            painter.setRenderHint(QPainter::SmoothPixmapTransform, effectiveResolutionDivisor() == 1U);
            painter.drawImage(boundsF, offscreenDisplay_);
        }
        painter.setPen(QColor("#3b4852"));
        painter.drawRect(bounds.adjusted(-1, -1, 0, 0));
    }
}
