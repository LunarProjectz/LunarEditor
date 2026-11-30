#include "viewport.hpp"
#include "widgets.hpp"
#include "../workspace/session.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <array>
#include <cmath>

namespace {

QToolButton* makeToolbarButton(const QString& text, const QString& objectName, const QString& accessible,
                               const QString& tooltip, bool checkable = false)
{
    auto* button = new QToolButton;
    button->setText(text);
    button->setObjectName(objectName);
    button->setAccessibleName(accessible);
    button->setToolTip(tooltip);
    button->setCheckable(checkable);
    button->setAutoRaise(false);
    return button;
}

} // namespace

QWidget* makePreview(StudioSession& session)
{
    auto* panel = new QWidget;
    panel->setObjectName("comp-viewer-panel");
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Hardware / render error banner (only visible on native GPU error; never silently falls back).
    auto* errorBar = new QWidget;
    errorBar->setObjectName("viewport-error-banner");
    errorBar->setVisible(false);
    errorBar->setStyleSheet(
        "QWidget#viewport-error-banner { background: #3b1f24; border-bottom: 1px solid #8a3f4a; }"
        "QLabel { background: transparent; color: #ffd9de; }");
    auto* errorLayout = new QHBoxLayout(errorBar);
    errorLayout->setContentsMargins(12, 6, 12, 6);
    errorLayout->setSpacing(8);
    auto* errorLabel = new QLabel;
    errorLabel->setObjectName("viewport-error-text");
    errorLabel->setWordWrap(true);
    auto* retryButton = makeToolbarButton(
        "Retry GPU", "viewport-retry-gpu", "Retry native GPU viewport",
        "Retry initializing the native GPU swapchain");
    retryButton->setVisible(false);
    errorLayout->addWidget(errorLabel, 1);
    errorLayout->addWidget(retryButton);
    layout->addWidget(errorBar);

    auto* viewport = new ViewportWidget(session, panel);
    layout->addWidget(viewport, 1);

    auto* controls = new QHBoxLayout;
    controls->setContentsMargins(10, 6, 10, 6);
    controls->setSpacing(6);

    auto* zoomCombo = new QComboBox;
    zoomCombo->setObjectName("viewport-zoom-combo");
    zoomCombo->setAccessibleName("Preview zoom");
    zoomCombo->addItems({"Fit", "25%", "50%", "100%", "200%", "400%"});

    auto* zoomOut = makeToolbarButton("-", "viewport-zoom-out", "Zoom out", "Zoom out");
    auto* zoomIn = makeToolbarButton("+", "viewport-zoom-in", "Zoom in", "Zoom in");
    auto* resetView = makeToolbarButton("Reset", "viewport-reset-view", "Reset view", "Fit and center viewport");
    auto* panToggle = makeToolbarButton(
        "Pan", "viewport-pan-toggle", "Pan tool",
        "Drag viewport to pan (also middle-drag or Alt+drag)", true);

    auto* zoomReadout = new QLabel;
    zoomReadout->setObjectName("viewport-zoom-readout");
    zoomReadout->setProperty("role", "accent");
    zoomReadout->setMinimumWidth(68);

    auto* resolution = new QComboBox;
    resolution->setObjectName("viewport-resolution-combo");
    resolution->setAccessibleName("Preview resolution");
    resolution->addItems({"Full", "Half", "Quarter", "Auto"});

    auto* channelR = makeToolbarButton("R", "channel-r", "Red channel", "Toggle red channel", true);
    auto* channelG = makeToolbarButton("G", "channel-g", "Green channel", "Toggle green channel", true);
    auto* channelB = makeToolbarButton("B", "channel-b", "Blue channel", "Toggle blue channel", true);
    auto* channelA = makeToolbarButton("A", "channel-a", "Alpha channel", "Toggle alpha channel", true);
    channelR->setProperty("channel", "r");
    channelG->setProperty("channel", "g");
    channelB->setProperty("channel", "b");
    channelA->setProperty("channel", "a");
    channelR->setChecked(true);
    channelG->setChecked(true);
    channelB->setChecked(true);
    channelA->setChecked(true);

    auto* transparency = new QCheckBox("Transparency");
    transparency->setObjectName("viewport-checkerboard");
    transparency->setChecked(true);

    auto* frameHud = new QLabel(viewport->isNativeMode() ? "-- ms" : "Offscreen");
    frameHud->setObjectName("viewport-frame-ms");
    frameHud->setProperty("role", "accent");

    auto* metrics = new QLabel;
    metrics->setObjectName("viewport-metrics");
    metrics->setProperty("role", "muted");

    controls->addWidget(zoomCombo);
    controls->addWidget(zoomOut);
    controls->addWidget(zoomIn);
    controls->addWidget(resetView);
    controls->addWidget(panToggle);
    controls->addWidget(zoomReadout);
    controls->addWidget(resolution);
    controls->addWidget(channelR);
    controls->addWidget(channelG);
    controls->addWidget(channelB);
    controls->addWidget(channelA);
    controls->addWidget(transparency);
    controls->addStretch(1);
    controls->addWidget(frameHud);
    controls->addWidget(metrics);
    layout->addLayout(controls);

    static constexpr std::array<double, 6> kZoomPresets{0.0, 0.25, 0.5, 1.0, 2.0, 4.0};

    const auto syncViewControls = [viewport, &session, zoomCombo, panToggle, zoomReadout, resolution,
                                   channelR, channelG, channelB, channelA, transparency, metrics] {
        const auto view = viewport->view();
        const double effective = viewport->effectiveZoom();
        const int percent = std::max(1, qRound(effective * 100.0));
        zoomReadout->setText(view.zoom <= 0.0
                                 ? QString("Fit · %1%").arg(percent)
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
            if (matched >= 0) {
                zoomCombo->setCurrentIndex(matched);
            }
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
            QString text = QString("%1 × %2  /  %3 fps  ·  %4×")
                               .arg(comp->width)
                               .arg(comp->height)
                               .arg(comp->frame_rate.value())
                               .arg(dpr, 0, 'f', 1);
            if (extent.width > 0U && extent.height > 0U) {
                text += QString(" (%1×%2)").arg(extent.width).arg(extent.height);
            }
            metrics->setText(text);
        }
    };

    QObject::connect(zoomCombo, &QComboBox::currentIndexChanged, viewport, [viewport](int index) {
        if (index >= 0 && index < static_cast<int>(kZoomPresets.size())) {
            viewport->setZoom(kZoomPresets[static_cast<std::size_t>(index)]);
        }
    });
    QObject::connect(zoomOut, &QToolButton::clicked, viewport, [viewport] { viewport->zoomBy(1.0 / 1.25); });
    QObject::connect(zoomIn, &QToolButton::clicked, viewport, [viewport] { viewport->zoomBy(1.25); });
    QObject::connect(resetView, &QToolButton::clicked, viewport, &ViewportWidget::resetView);
    QObject::connect(panToggle, &QToolButton::toggled, viewport, &ViewportWidget::setPanToolActive);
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

    QObject::connect(
        viewport, &ViewportWidget::telemetryChanged, panel,
        [viewport, frameHud, syncViewControls](bool presented, double frameMs, std::uint32_t, std::uint32_t) {
            if (!viewport->isNativeMode()) {
                frameHud->setText("Offscreen");
            } else if (!viewport->lastError().isEmpty()) {
                frameHud->setText("GPU Error");
            } else if (presented) {
                frameHud->setText(QString("%1 ms").arg(frameMs, 0, 'f', 1));
            }
            syncViewControls();
        });

    QObject::connect(
        viewport, &ViewportWidget::errorChanged, panel,
        [errorBar, errorLabel, retryButton, frameHud](const QString& error, bool fatal) {
            const bool hasError = !error.isEmpty();
            errorBar->setVisible(hasError);
            errorLabel->setText(error);
            retryButton->setVisible(fatal);
            if (hasError) {
                frameHud->setText("GPU Error");
            }
        });

    syncViewControls();
    return panel;
}
