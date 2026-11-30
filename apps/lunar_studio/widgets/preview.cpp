#include "viewport.hpp"
#include "widgets.hpp"
#include "../ui/icons.hpp"
#include "../ui/tokens.hpp"
#include "../workspace/session.hpp"
#include "lunar/core/evaluator.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <array>
#include <cmath>

namespace {

using namespace lunar::ui;

QToolButton* makeCompactButton(const QString& text, const QString& objectName, const QString& accessible,
                               const QString& tooltip, bool checkable = false)
{
    auto* button = new QToolButton;
    button->setText(text);
    button->setObjectName(objectName);
    button->setAccessibleName(accessible);
    button->setToolTip(tooltip);
    button->setCheckable(checkable);
    button->setProperty("aeFlat", true);
    button->setAutoRaise(true);
    button->setFixedHeight(18);
    return button;
}

// Non-readback vector guide & selected-layer overlay painted purely from CompState.
class ViewerOverlay final : public QWidget {
public:
    ViewerOverlay(StudioSession& session, ViewportWidget& viewport, QWidget* parent)
        : QWidget(parent), session_(session), viewport_(viewport)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setAttribute(Qt::WA_TranslucentBackground);
        setObjectName("viewport-guides-overlay");
        setVisible(false);
    }

    bool showSafeGuides{false};
    bool showGrid{false};
    bool showLayerBounds{false};

    void syncVisibility()
    {
        setVisible(showSafeGuides || showGrid || showLayerBounds);
        if (isVisible()) {
            raise();
            update();
        }
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        const auto comp = session_.snapshot();
        if (!comp || comp->width <= 0 || comp->height <= 0)
            return;

        const double zoom = viewport_.effectiveZoom();
        const auto view = viewport_.view();
        const double compW = static_cast<double>(comp->width) * zoom;
        const double compH = static_cast<double>(comp->height) * zoom;
        const double cx = 0.5 * width() + view.pan_x;
        const double cy = 0.5 * height() + view.pan_y;
        const QRectF compRect(cx - 0.5 * compW, cy - 0.5 * compH, compW, compH);

        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        if (showGrid) {
            p.setPen(QPen(QColor(110, 165, 240, 64), 1.0));
            const int step = std::max(16, static_cast<int>(std::round(80.0 * zoom)));
            for (double x = compRect.left(); x <= compRect.right(); x += step)
                p.drawLine(QPointF(x, compRect.top()), QPointF(x, compRect.bottom()));
            for (double y = compRect.top(); y <= compRect.bottom(); y += step)
                p.drawLine(QPointF(compRect.left(), y), QPointF(compRect.right(), y));
        }

        if (showSafeGuides) {
            p.setPen(QPen(QColor(235, 235, 235, 130), 1.0, Qt::DashLine));
            p.drawRect(compRect.adjusted(compW * 0.05, compH * 0.05, -compW * 0.05, -compH * 0.05));
            p.drawRect(compRect.adjusted(compW * 0.10, compH * 0.10, -compW * 0.10, -compH * 0.10));
            p.setPen(QPen(QColor(235, 235, 235, 160), 1.0));
            p.drawLine(QPointF(cx - 10, cy), QPointF(cx + 10, cy));
            p.drawLine(QPointF(cx, cy - 10), QPointF(cx, cy + 10));
        }

        if (showLayerBounds) {
            const auto it = std::ranges::find(comp->layers, session_.selectedLayer(), &lunar::LayerState::id);
            if (it != comp->layers.end()) {
                const auto posVal = lunar::evaluate_property_value_only(it->transform.position, session_.playhead());
                const auto scaleVal = lunar::evaluate_property_value_only(it->transform.scale, session_.playhead());
                const auto pos = std::holds_alternative<glm::dvec3>(posVal) ? std::get<glm::dvec3>(posVal)
                                                                            : glm::dvec3(comp->width * 0.5, comp->height * 0.5, 0.0);
                const auto scl = std::holds_alternative<glm::dvec3>(scaleVal) ? std::get<glm::dvec3>(scaleVal) : glm::dvec3(100.0);
                const double lx = compRect.left() + pos.x * zoom;
                const double ly = compRect.top() + pos.y * zoom;
                const double bw = std::max(24.0, compW * 0.25 * (std::abs(scl.x) / 100.0));
                const double bh = std::max(24.0, compH * 0.25 * (std::abs(scl.y) / 100.0));
                const QRectF box(lx - bw * 0.5, ly - bh * 0.5, bw, bh);

                p.setPen(QPen(kAccentBlue, 1.0));
                p.setBrush(Qt::NoBrush);
                p.drawRect(box);
                p.setBrush(kTextPrimary);
                for (const QPointF& pt : {box.topLeft(), box.topRight(), box.bottomLeft(), box.bottomRight()})
                    p.drawRect(QRectF(pt.x() - 2.5, pt.y() - 2.5, 5.0, 5.0));
                p.setPen(QPen(kAccentBlue, 1.2));
                p.drawEllipse(QPointF(lx, ly), 5.0, 5.0);
                p.drawLine(QPointF(lx - 8, ly), QPointF(lx + 8, ly));
                p.drawLine(QPointF(lx, ly - 8), QPointF(lx, ly + 8));
            }
        }
    }

private:
    StudioSession& session_;
    ViewportWidget& viewport_;
};

// Pure-dark #0e0e0e AE matte framing surround around the native zero-readback GPU ViewportWidget
class ViewportContainer final : public QWidget {
public:
    ViewportContainer(ViewportWidget* viewport, ViewerOverlay* overlay, QWidget* parent)
        : QWidget(parent), viewport_(viewport), overlay_(overlay)
    {
        setStyleSheet("background: #0e0e0e;");
        viewport_->setParent(this);
        overlay_->setParent(this);
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QWidget::resizeEvent(event);
        const int padX = (width() > 200) ? 14 : 0;
        const int padY = (height() > 140) ? 10 : 0;
        const QRect inner = rect().adjusted(padX, padY, -padX, -padY);
        viewport_->setGeometry(inner);
        overlay_->setGeometry(inner);
        if (overlay_->isVisible())
            overlay_->raise();
    }

private:
    ViewportWidget* viewport_;
    ViewerOverlay* overlay_;
};

} // namespace

QWidget* makePreview(StudioSession& session)
{
    auto* panel = new QWidget;
    panel->setObjectName("comp-viewer-panel");
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Hardware / render error banner (only visible on native GPU error; never silently falls back)
    auto* errorBar = new QWidget(panel);
    errorBar->setObjectName("viewport-error-banner");
    errorBar->setVisible(false);
    errorBar->setStyleSheet(
        "QWidget#viewport-error-banner { background: #3b1f24; border-bottom: 1px solid #8a3f4a; }"
        "QLabel { background: transparent; color: #ffd9de; }");
    auto* errorLayout = new QHBoxLayout(errorBar);
    errorLayout->setContentsMargins(10, 4, 10, 4);
    errorLayout->setSpacing(8);
    auto* errorLabel = new QLabel(errorBar);
    errorLabel->setObjectName("viewport-error-text");
    errorLabel->setWordWrap(true);
    auto* retryButton = makeCompactButton(
        "Retry GPU", "viewport-retry-gpu", "Retry native GPU viewport",
        "Retry initializing the native GPU swapchain");
    retryButton->setVisible(false);
    errorLayout->addWidget(errorLabel, 1);
    errorLayout->addWidget(retryButton);
    layout->addWidget(errorBar);

    // Zero-readback GPU Viewport + optional non-readback vector guide overlay inside #0e0e0e matte surround
    auto* viewport = new ViewportWidget(session, panel);
    auto* overlay = new ViewerOverlay(session, *viewport, panel);
    auto* container = new ViewportContainer(viewport, overlay, panel);
    layout->addWidget(container, 1);

    // Seamless AE 2026 Comp Viewer bottom strip (24px, #323232)
    auto* strip = new QWidget(panel);
    strip->setObjectName("viewport-control-strip");
    strip->setFixedHeight(kViewerStripHeight);
    strip->setStyleSheet("QWidget#viewport-control-strip { background: #323232; border-top: 1px solid #222222; }");
    auto* controls = new QHBoxLayout(strip);
    controls->setContentsMargins(6, 2, 8, 2);
    controls->setSpacing(4);

    auto* zoomCombo = new QComboBox(strip);
    zoomCombo->setObjectName("viewport-zoom-combo");
    zoomCombo->setAccessibleName("Preview zoom");
    zoomCombo->setProperty("aeFlat", true);
    zoomCombo->addItems({"Fit", "25%", "50%", "100%", "200%", "400%"});
    zoomCombo->setFixedWidth(54);
    zoomCombo->setFixedHeight(18);

    auto* zoomOut = makeCompactButton("-", "viewport-zoom-out", "Zoom out", "Zoom out");
    zoomOut->setFixedWidth(16);
    auto* zoomIn = makeCompactButton("+", "viewport-zoom-in", "Zoom in", "Zoom in");
    zoomIn->setFixedWidth(16);
    auto* resetView = makeCompactButton("", "viewport-reset-view", "Reset view", "Fit and center viewport");
    resetView->setIcon(makeIcon(IconId::FitAll, 12, kTextSecondary));
    resetView->setIconSize(QSize(12, 12));
    resetView->setFixedWidth(18);

    auto* panToggle = makeCompactButton("", "viewport-pan-toggle", "Pan tool",
                                        "Hand / Pan tool (H, middle-drag, or Alt+drag)", true);
    panToggle->setIcon(makeIcon(IconId::Hand, 12, kTextSecondary, kAccentBlue));
    panToggle->setIconSize(QSize(12, 12));
    panToggle->setFixedWidth(18);

    auto* zoomReadout = new QLabel(strip);
    zoomReadout->setObjectName("viewport-zoom-readout");
    zoomReadout->setProperty("role", "muted");
    zoomReadout->setMinimumWidth(40);
    zoomReadout->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

    // Safe Guides / Grid / Bounds menu button
    auto* guidesBtn = makeCompactButton("", "viewport-guides-btn", "Guides and overlays",
                                        "Title/Action Safe Guides, Grid & Layer Controls", true);
    guidesBtn->setIcon(makeIcon(IconId::SafeGuides, 12, kTextSecondary, kAccentBlue));
    guidesBtn->setIconSize(QSize(12, 12));
    guidesBtn->setFixedWidth(20);
    guidesBtn->setPopupMode(QToolButton::InstantPopup);
    auto* guidesMenu = new QMenu(guidesBtn);
    auto* actSafe = guidesMenu->addAction("Title/Action Safe");
    actSafe->setCheckable(true);
    auto* actGrid = guidesMenu->addAction("Proportional Grid");
    actGrid->setCheckable(true);
    auto* actBounds = guidesMenu->addAction("Layer Bounding Box & Anchor");
    actBounds->setCheckable(true);
    guidesBtn->setMenu(guidesMenu);

    auto* resolution = new QComboBox(strip);
    resolution->setObjectName("viewport-resolution-combo");
    resolution->setAccessibleName("Preview resolution");
    resolution->setProperty("aeFlat", true);
    resolution->addItems({"Full", "Half", "Quarter", "Auto"});
    resolution->setFixedWidth(68);
    resolution->setFixedHeight(18);

    auto* channelR = new QToolButton(strip);
    auto* channelG = new QToolButton(strip);
    auto* channelB = new QToolButton(strip);
    auto* channelA = new QToolButton(strip);
    const std::array<std::tuple<QToolButton*, const char*, const char*, const char*, const char*>, 4> chDefs{{
        {channelR, "R", "channel-r", "Red channel", "r"},
        {channelG, "G", "channel-g", "Green channel", "g"},
        {channelB, "B", "channel-b", "Blue channel", "b"},
        {channelA, "A", "channel-a", "Alpha channel", "a"},
    }};
    for (const auto& [btn, txt, obj, acc, prop] : chDefs) {
        btn->setText(txt);
        btn->setObjectName(obj);
        btn->setAccessibleName(acc);
        btn->setToolTip(QString("Toggle %1").arg(acc));
        btn->setCheckable(true);
        btn->setChecked(true);
        btn->setProperty("channel", prop);
        btn->setFixedSize(16, 16);
    }

    auto* transparency = new QCheckBox(strip);
    transparency->setObjectName("viewport-checkerboard");
    transparency->setAccessibleName("Toggle Transparency Grid");
    transparency->setToolTip("Toggle Transparency Grid");
    transparency->setChecked(true);

    auto* cameraLbl = new QLabel("Active Camera", strip);
    cameraLbl->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    cameraLbl->setProperty("role", "muted");

    auto* bpcLbl = new QLabel("32 bpc", strip);
    bpcLbl->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    bpcLbl->setProperty("role", "muted");

    auto* frameHud = new QLabel(viewport->isNativeMode() ? "-- ms" : "Offscreen", strip);
    frameHud->setObjectName("viewport-frame-ms");
    frameHud->setProperty("role", "muted");

    auto* metrics = new QLabel(strip);
    metrics->setObjectName("viewport-metrics");
    metrics->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    metrics->setMinimumWidth(0);
    metrics->setProperty("role", "muted");

    controls->addWidget(zoomCombo);
    controls->addWidget(zoomOut);
    controls->addWidget(zoomIn);
    controls->addWidget(resetView);
    controls->addWidget(panToggle);
    controls->addWidget(zoomReadout);
    controls->addSpacing(2);
    controls->addWidget(guidesBtn);
    controls->addWidget(resolution);
    controls->addSpacing(2);
    controls->addWidget(channelR);
    controls->addWidget(channelG);
    controls->addWidget(channelB);
    controls->addWidget(channelA);
    controls->addSpacing(2);
    controls->addWidget(transparency);
    controls->addSpacing(6);
    controls->addWidget(cameraLbl);
    controls->addSpacing(8);
    controls->addWidget(bpcLbl);
    controls->addStretch(1);
    controls->addWidget(frameHud);
    controls->addSpacing(6);
    controls->addWidget(metrics);
    layout->addWidget(strip);

    static constexpr std::array<double, 6> kZoomPresets{0.0, 0.25, 0.5, 1.0, 2.0, 4.0};

    const auto syncViewControls = [viewport, overlay, &session, zoomCombo, panToggle, zoomReadout, resolution,
                                   channelR, channelG, channelB, channelA, transparency, metrics] {
        const auto view = viewport->view();
        const double effective = viewport->effectiveZoom();
        const int percent = std::max(1, qRound(effective * 100.0));
        zoomReadout->setText(view.zoom <= 0.0
                                 ? QString("Fit %1%").arg(percent)
                                 : QString("%1%").arg(percent));

        {
            const QSignalBlocker blocker(zoomCombo);
            int matched = -1;
            for (int i = 0; i < static_cast<int>(kZoomPresets.size()); ++i) {
                if (std::abs(view.zoom - kZoomPresets[static_cast<std::size_t>(i)]) < 1.0e-4) {
                    matched = i;
                    break;
                }
            }
            if (matched >= 0)
                zoomCombo->setCurrentIndex(matched);
        }
        {
            const QSignalBlocker blocker(panToggle);
            panToggle->setChecked(viewport->panToolActive());
        }
        {
            const QSignalBlocker blocker(resolution);
            const int resIdx = viewport->resolutionDivisor() == 4U ? 2
                : viewport->resolutionDivisor() == 2U ? 1 : viewport->resolutionDivisor() == 0U ? 3 : 0;
            resolution->setCurrentIndex(resIdx);
        }
        {
            const QSignalBlocker bR(channelR), bG(channelG), bB(channelB), bA(channelA);
            channelR->setChecked((view.channels & ViewportWidget::kChannelRed) != 0U);
            channelG->setChecked((view.channels & ViewportWidget::kChannelGreen) != 0U);
            channelB->setChecked((view.channels & ViewportWidget::kChannelBlue) != 0U);
            channelA->setChecked((view.channels & ViewportWidget::kChannelAlpha) != 0U);
        }
        {
            const QSignalBlocker blocker(transparency);
            transparency->setChecked(view.checkerboard);
        }

        if (const auto comp = session.snapshot()) {
            const auto extent = viewport->surfaceExtent();
            const double dpr = view.device_pixel_ratio > 0.0 ? view.device_pixel_ratio : viewport->devicePixelRatioF();
            QString text = QString("%1\u00d7%2  %3fps  %4x")
                               .arg(comp->width)
                               .arg(comp->height)
                               .arg(comp->frame_rate.value(), 0, 'f', 0)
                               .arg(dpr, 0, 'f', 1);
            if (extent.width > 0U && extent.height > 0U)
                text += QString(" (%1\u00d7%2)").arg(extent.width).arg(extent.height);
            metrics->setText(text);
        }
        if (overlay->isVisible())
            overlay->update();
    };

    const auto syncGuides = [overlay, guidesBtn, actSafe, actGrid, actBounds] {
        overlay->showSafeGuides = actSafe->isChecked();
        overlay->showGrid = actGrid->isChecked();
        overlay->showLayerBounds = actBounds->isChecked();
        guidesBtn->setChecked(overlay->showSafeGuides || overlay->showGrid || overlay->showLayerBounds);
        overlay->syncVisibility();
    };
    QObject::connect(actSafe, &QAction::toggled, overlay, syncGuides);
    QObject::connect(actGrid, &QAction::toggled, overlay, syncGuides);
    QObject::connect(actBounds, &QAction::toggled, overlay, syncGuides);

    QObject::connect(zoomCombo, &QComboBox::currentIndexChanged, viewport, [viewport](int index) {
        if (index >= 0 && index < static_cast<int>(kZoomPresets.size()))
            viewport->setZoom(kZoomPresets[static_cast<std::size_t>(index)]);
    });
    QObject::connect(zoomOut, &QToolButton::clicked, viewport, [viewport] { viewport->zoomBy(1.0 / 1.25); });
    QObject::connect(zoomIn, &QToolButton::clicked, viewport, [viewport] { viewport->zoomBy(1.25); });
    QObject::connect(resetView, &QToolButton::clicked, viewport, &ViewportWidget::resetView);
    QObject::connect(panToggle, &QToolButton::toggled, viewport, &ViewportWidget::setPanToolActive);
    QObject::connect(&session, &StudioSession::toolChanged, viewport, [&session, viewport] {
        viewport->setPanToolActive(session.activeTool() == StudioSession::Tool::Hand);
    });
    QObject::connect(resolution, &QComboBox::currentIndexChanged, viewport, [viewport](int index) {
        viewport->setResolutionDivisor(index == 3 ? 0U : 1U << std::clamp(index, 0, 2));
    });
    QObject::connect(channelR, &QToolButton::toggled, viewport, [viewport](bool on) {
        viewport->setChannelEnabled(ViewportWidget::kChannelRed, on);
    });
    QObject::connect(channelG, &QToolButton::toggled, viewport, [viewport](bool on) {
        viewport->setChannelEnabled(ViewportWidget::kChannelGreen, on);
    });
    QObject::connect(channelB, &QToolButton::toggled, viewport, [viewport](bool on) {
        viewport->setChannelEnabled(ViewportWidget::kChannelBlue, on);
    });
    QObject::connect(channelA, &QToolButton::toggled, viewport, [viewport](bool on) {
        viewport->setChannelEnabled(ViewportWidget::kChannelAlpha, on);
    });
    QObject::connect(transparency, &QCheckBox::toggled, viewport, &ViewportWidget::setCheckerboard);
    QObject::connect(retryButton, &QToolButton::clicked, viewport, &ViewportWidget::retryNative);

    QObject::connect(viewport, &ViewportWidget::viewChanged, panel, syncViewControls);
    QObject::connect(&session, &StudioSession::sceneChanged, panel, syncViewControls);
    QObject::connect(&session, &StudioSession::selectionChanged, overlay, [overlay] {
        if (overlay->isVisible())
            overlay->update();
    });
    QObject::connect(&session, &StudioSession::timeChanged, overlay, [overlay] {
        if (overlay->isVisible())
            overlay->update();
    });

    QObject::connect(
        viewport, &ViewportWidget::telemetryChanged, panel,
        [viewport, frameHud, syncViewControls](bool presented, double frameMs, std::uint32_t, std::uint32_t) {
            if (!viewport->isNativeMode())
                frameHud->setText("Offscreen");
            else if (!viewport->lastError().isEmpty())
                frameHud->setText("GPU Error");
            else if (presented)
                frameHud->setText(QString("%1 ms").arg(frameMs, 0, 'f', 1));
            syncViewControls();
        });

    QObject::connect(
        viewport, &ViewportWidget::errorChanged, panel,
        [errorBar, errorLabel, retryButton, frameHud](const QString& error, bool fatal) {
            const bool hasError = !error.isEmpty();
            errorBar->setVisible(hasError);
            errorLabel->setText(error);
            retryButton->setVisible(fatal);
            if (hasError)
                frameHud->setText("GPU Error");
        });

    syncViewControls();
    return panel;
}
