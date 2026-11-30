#include "widgets.hpp"
#include "graph_editor.hpp"
#include "timeline_widget.hpp"
#include "../ui/icons.hpp"
#include "../ui/tokens.hpp"
#include "../workspace/session.hpp"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QSlider>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

QWidget* makeTimelinePanel(StudioSession& session)
{
    using namespace lunar::ui;

    auto* panel = new QWidget;
    panel->setObjectName("timeline-panel");
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Row 1: Pure AE 2026 Composition Tab Strip (23px, #282828, active tab seamless #323232)
    auto* topBar = new QWidget(panel);
    topBar->setObjectName("timeline-top-strip");
    topBar->setFixedHeight(kTabHeight + 1);
    topBar->setStyleSheet("QWidget#timeline-top-strip { background: #282828; border-bottom: 1px solid #242424; }");
    auto* topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(0, 0, 6, 0);
    topLayout->setSpacing(0);

    auto* compTabs = new QTabBar(topBar);
    compTabs->setObjectName("timeline-comp-tabs");
    compTabs->setExpanding(false);
    compTabs->setDrawBase(false);
    compTabs->setDocumentMode(true);
    compTabs->setIconSize(QSize(12, 12));
    topLayout->addWidget(compTabs);
    topLayout->addStretch(1);

    layout->addWidget(topBar);

    // Main TimelineWidget with embedded synchronized GraphEditorWidget
    auto* timeline = new TimelineWidget(session, panel);
    auto* graph = new GraphEditorWidget(session, timeline, true);
    graph->setObjectName("timeline-embedded-graph");
    timeline->setGraphWidget(graph);

    // AE 2026 Row-2 Embedded Controls: Pill Search + Graph Editor Toggle sit inside TimelineWidget's
    // 36px left header beside the stacked 2-line Timecode and Master Timeline Switches.
    auto* search = new QLineEdit(timeline);
    search->setObjectName("timeline-search");
    search->setProperty("aeSearch", true);
    search->setAccessibleName("Filter timeline layers");
    search->setPlaceholderText("Search");
    search->setClearButtonEnabled(true);
    search->setFixedHeight(19);
    search->raise();

    auto* graphBtn = new QToolButton(timeline);
    graphBtn->setObjectName("timeline-graph-toggle");
    graphBtn->setProperty("aeFlat", true);
    graphBtn->setAccessibleName("Graph Editor");
    graphBtn->setToolTip("Graph Editor \u2014 Toggle integrated Value/Speed Graph (Shift+F3)");
    graphBtn->setIcon(makeIcon(IconId::GraphEditor, 15, kTextSecondary, kAccentBlue));
    graphBtn->setIconSize(QSize(15, 15));
    graphBtn->setCheckable(true);
    graphBtn->setFixedSize(22, 20);
    graphBtn->raise();

    const auto layoutEmbeddedHeader = [search, graphBtn](int splitX) {
        // Left header anatomy (36px tall):
        // [0..112]: Stacked 2-line Timecode
        // [116..splitX-104]: Inline AE pill search box
        // [splitX-96..splitX-34]: Shy / FrameBlend / MotionBlur master toggles (painted in TimelineWidget)
        // [splitX-28..splitX-6]: Graph Editor toggle button
        const int gx = std::max(120, splitX - 28);
        graphBtn->setGeometry(gx, 8, 22, 20);

        const int searchX = 116;
        const int searchMaxRight = gx - 72;
        const int avail = searchMaxRight - searchX;
        if (avail >= 76) {
            search->setVisible(true);
            search->setGeometry(searchX, 8, std::clamp(avail, 76, 220), 19);
        } else {
            search->setVisible(false);
        }
    };
    QObject::connect(timeline, &TimelineWidget::trackSplitChanged, panel, layoutEmbeddedHeader);
    layoutEmbeddedHeader(timeline->trackAreaRect().left());

    layout->addWidget(timeline, 1);

    // Bottom AE 2026 Timeline Footer Strip (22px, seamless #323232)
    auto* footer = new QWidget(panel);
    footer->setObjectName("timeline-footer");
    footer->setFixedHeight(kTimelineFooterHeight);
    footer->setStyleSheet("QWidget#timeline-footer { background: #323232; border-top: 1px solid #242424; }");
    auto* footLayout = new QHBoxLayout(footer);
    footLayout->setContentsMargins(6, 0, 8, 0);
    footLayout->setSpacing(4);

    // Authentic AE bottom-left Timeline Pane Toggles (Layer Switches, Transfer Modes, In/Out)
    const auto makePaneToggle = [&](const char* name, IconId iconId, const char* tip, bool checked) {
        auto* btn = new QToolButton(footer);
        btn->setObjectName(name);
        btn->setProperty("aeFlat", true);
        btn->setToolTip(tip);
        btn->setCheckable(true);
        btn->setChecked(checked);
        btn->setIcon(makeIcon(iconId, 15, QColor("#787878"), QColor("#d0d0d0")));
        btn->setIconSize(QSize(15, 15));
        btn->setFixedSize(21, 18);
        return btn;
    };
    footLayout->addWidget(makePaneToggle("timeline-pane-switches", IconId::LayerSwitchesPane,
                                         "Expand or Collapse the Layer Switches pane", true));
    footLayout->addWidget(makePaneToggle("timeline-pane-modes", IconId::TransferModesPane,
                                         "Expand or Collapse the Transfer Controls pane", true));
    footLayout->addWidget(makePaneToggle("timeline-pane-inout", IconId::InOutPane,
                                         "Expand or Collapse the In/Out Duration pane", false));

    auto* footSep = new QFrame(footer);
    footSep->setFrameShape(QFrame::VLine);
    footSep->setFixedSize(1, 12);
    footSep->setStyleSheet("background: #444444; border: 0;");
    footLayout->addSpacing(3);
    footLayout->addWidget(footSep);
    footLayout->addSpacing(4);

    auto* statusLbl = new QLabel(footer);
    statusLbl->setObjectName("timeline-status-label");
    statusLbl->setProperty("role", "muted");
    footLayout->addWidget(statusLbl);

    footLayout->addStretch(1);

    // Authentic AE Time Zoom Controls (Small Mountains, Zoom Slider, Big Mountains, Fit All)
    auto* zoomOutBtn = new QToolButton(footer);
    zoomOutBtn->setObjectName("timeline-zoom-out");
    zoomOutBtn->setProperty("aeFlat", true);
    zoomOutBtn->setToolTip("Zoom out timeline");
    zoomOutBtn->setIcon(makeIcon(IconId::SmallMountains, 14, kTextSecondary));
    zoomOutBtn->setIconSize(QSize(14, 14));
    zoomOutBtn->setFixedSize(20, 18);

    auto* zoomSlider = new QSlider(Qt::Horizontal, footer);
    zoomSlider->setObjectName("timeline-zoom-slider");
    zoomSlider->setAccessibleName("Timeline zoom");
    zoomSlider->setRange(0, 100);
    zoomSlider->setValue(0);
    zoomSlider->setFixedWidth(124);

    auto* zoomInBtn = new QToolButton(footer);
    zoomInBtn->setObjectName("timeline-zoom-in");
    zoomInBtn->setProperty("aeFlat", true);
    zoomInBtn->setToolTip("Zoom in timeline");
    zoomInBtn->setIcon(makeIcon(IconId::BigMountains, 14, kTextSecondary));
    zoomInBtn->setIconSize(QSize(14, 14));
    zoomInBtn->setFixedSize(20, 18);

    auto* fitZoomBtn = new QToolButton(footer);
    fitZoomBtn->setObjectName("timeline-fit-zoom");
    fitZoomBtn->setProperty("aeFlat", true);
    fitZoomBtn->setToolTip("Fit entire composition duration");
    fitZoomBtn->setIcon(makeIcon(IconId::FitAll, 13, kTextSecondary));
    fitZoomBtn->setIconSize(QSize(13, 13));
    fitZoomBtn->setFixedSize(20, 18);

    footLayout->addWidget(zoomOutBtn);
    footLayout->addWidget(zoomSlider);
    footLayout->addWidget(zoomInBtn);
    footLayout->addWidget(fitZoomBtn);
    layout->addWidget(footer);

    // Sync Composition Tabs with ProjectDocument
    const auto refreshTabs = [&session, compTabs, statusLbl] {
        const QSignalBlocker block(compTabs);
        while (compTabs->count() > 0)
            compTabs->removeTab(0);
        const auto& project = session.document().project();
        const auto activeId = session.document().active_comp_id();
        const QIcon compIcon = makeIcon(IconId::Comp, 12, kTextSecondary);
        int activeIndex = 0;
        for (int i = 0; i < static_cast<int>(project.comps.size()); ++i) {
            const auto& comp = project.comps[static_cast<std::size_t>(i)];
            const int idx = compTabs->addTab(compIcon, QString::fromStdString(comp.name));
            compTabs->setTabData(idx, QVariant::fromValue<qulonglong>(comp.id));
            if (comp.id == activeId)
                activeIndex = idx;
        }
        if (compTabs->count() > 0)
            compTabs->setCurrentIndex(activeIndex);
        if (const auto snap = session.snapshot()) {
            const double sec = static_cast<double>(snap->duration) / static_cast<double>(lunar::kTicksPerSecond);
            statusLbl->setText(QString("%1 layers  \u00b7  %2\u00d7%3  \u00b7  %4s @ %5 fps")
                                   .arg(snap->layers.size())
                                   .arg(snap->width)
                                   .arg(snap->height)
                                   .arg(sec, 0, 'f', 1)
                                   .arg(snap->frame_rate.value(), 0, 'f', 2));
        }
    };

    QObject::connect(compTabs, &QTabBar::currentChanged, panel, [&session, compTabs](int idx) {
        if (idx >= 0) {
            const auto id = compTabs->tabData(idx).toULongLong();
            if (id != 0 && id != session.document().active_comp_id())
                session.openComposition(id);
        }
    });

    QObject::connect(search, &QLineEdit::textChanged, timeline, &TimelineWidget::setSearchFilter);

    QObject::connect(graphBtn, &QToolButton::toggled, timeline, &TimelineWidget::setGraphVisible);
    QObject::connect(timeline, &TimelineWidget::graphVisibleChanged, graphBtn, [graphBtn](bool visible) {
        const QSignalBlocker block(graphBtn);
        graphBtn->setChecked(visible);
    });

    QObject::connect(zoomOutBtn, &QToolButton::clicked, timeline, [timeline] {
        timeline->zoomTimeline(1.4, 0.5);
    });
    QObject::connect(zoomInBtn, &QToolButton::clicked, timeline, [timeline] {
        timeline->zoomTimeline(0.7, 0.5);
    });
    QObject::connect(fitZoomBtn, &QToolButton::clicked, timeline, [&session, timeline] {
        if (const auto comp = session.snapshot())
            timeline->setViewRange(0, comp->duration);
    });

    QObject::connect(zoomSlider, &QSlider::valueChanged, timeline, [&session, timeline](int val) {
        const auto comp = session.snapshot();
        if (!comp || comp->duration <= 0)
            return;
        // Exponential zoom: 0 => full duration, 100 => ~8 frames
        const double frac = static_cast<double>(val) / 100.0;
        const double minSpan = static_cast<double>(std::max<lunar::TimeTicks>(
            lunar::ticks_from_frame(8, comp->frame_rate), 1));
        const double maxSpan = static_cast<double>(comp->duration);
        const double span = maxSpan * std::pow(minSpan / std::max(1.0, maxSpan), frac);
        const auto [curS, curE] = timeline->viewRange();
        const double center = 0.5 * static_cast<double>(curS + curE);
        lunar::TimeTicks nextS = static_cast<lunar::TimeTicks>(std::llround(center - 0.5 * span));
        lunar::TimeTicks nextE = nextS + static_cast<lunar::TimeTicks>(std::llround(span));
        if (nextS < 0) {
            nextE -= nextS;
            nextS = 0;
        }
        if (nextE > comp->duration) {
            nextS = std::max<lunar::TimeTicks>(0, nextS - (nextE - comp->duration));
            nextE = comp->duration;
        }
        timeline->setViewRange(nextS, nextE);
    });

    QObject::connect(timeline, &TimelineWidget::viewRangeChanged, zoomSlider, [&session, zoomSlider](lunar::TimeTicks s, lunar::TimeTicks e) {
        const auto comp = session.snapshot();
        if (!comp || comp->duration <= 0)
            return;
        const double minSpan = static_cast<double>(std::max<lunar::TimeTicks>(
            lunar::ticks_from_frame(8, comp->frame_rate), 1));
        const double maxSpan = static_cast<double>(comp->duration);
        const double ratio = std::clamp(static_cast<double>(e - s) / std::max(1.0, maxSpan), minSpan / maxSpan, 1.0);
        const double frac = std::log(ratio) / std::log(std::max(1.0e-6, minSpan / maxSpan));
        const QSignalBlocker block(zoomSlider);
        zoomSlider->setValue(std::clamp(static_cast<int>(std::llround(frac * 100.0)), 0, 100));
    });

    QObject::connect(&session, &StudioSession::sceneChanged, panel, refreshTabs);
    refreshTabs();
    return panel;
}
