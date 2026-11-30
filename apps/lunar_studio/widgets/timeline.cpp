#include "widgets.hpp"
#include "timeline_widget.hpp"
#include "graph_editor.hpp"
#include "../ui/icons.hpp"
#include "../ui/tokens.hpp"
#include "../workspace/session.hpp"
#include "lunar/core/evaluator.hpp"

#include <QAction>
#include <QApplication>
#include <QFontMetrics>
#include <QHelpEvent>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSettings>
#include <QToolTip>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

using namespace lunar;
using namespace lunar::ui;

constexpr int kTimeNavHeight = 12;     // Top Time Navigator bar (right side)
constexpr int kTopBarHeight = 36;      // Left: Stacked 2-line Timecode + Search + Master Switches | Right: Time Nav + Ruler
constexpr int kColHeaderHeight = 20;   // Left: Column headers | Right: AE Work Area Bar
constexpr int kHeaderTotal = kTopBarHeight + kColHeaderHeight; // 56px
constexpr int kTimelineRowHeight = 21; // Compact AE row height (>40,000px scroll range at 2,005 layers)
constexpr int kScrollbarWidth = 14;
constexpr auto kColumnsSettingsKey = "workspace/timelineColumns";

// 16 AE Timeline columns:
// 0:Eye, 1:Audio, 2:Solo, 3:Lock, 4:LayerName, 5:Shy, 6:Col, 7:Quality, 8:FX, 9:FB, 10:MB, 11:Adj, 12:3D, 13:Mode, 14:Matte, 15:Parent
constexpr int kColCount = 16;
constexpr int kColEye = 0;
constexpr int kColAudio = 1;
constexpr int kColSolo = 2;
constexpr int kColLock = 3;
constexpr int kColName = 4;
constexpr int kColShy = 5;
constexpr int kColCollapse = 6;
constexpr int kColQuality = 7;
constexpr int kColFx = 8;
constexpr int kColFrameBlend = 9;
constexpr int kColMotionBlur = 10;
constexpr int kColAdj = 11;
constexpr int kCol3D = 12;
constexpr int kColMode = 13;
constexpr int kColMatte = 14;
constexpr int kColParent = 15;

constexpr std::array<int, kColCount> kDefaultWidths{
    17, 17, 17, 17, 186, 17, 17, 17, 17, 17, 17, 17, 17, 68, 76, 88};
constexpr std::array<int, kColCount> kMinWidths{
    15, 15, 15, 15, 96, 15, 15, 15, 15, 15, 15, 15, 15, 48, 54, 58};

constexpr std::array blendNames{
    "Normal", "Add", "Multiply", "Screen", "Overlay", "Soft Light",
    "Hard Light", "Difference", "Exclusion", "Color Dodge", "Linear Dodge", "Darken",
    "Lighten", "Silhouette Alpha", "Stencil Alpha"};
constexpr std::array matteNames{"None", "Alpha", "Alpha Inverted", "Luma", "Luma Inverted"};

std::pair<std::int64_t, std::int64_t> computeRulerSteps(double pxPerSec, double fps)
{
    std::int64_t majorFrames = static_cast<std::int64_t>(std::llround(std::max(1.0, fps)));
    if (pxPerSec > 260.0)
        majorFrames = std::max<std::int64_t>(1, majorFrames / 4);
    else if (pxPerSec > 130.0)
        majorFrames = std::max<std::int64_t>(1, majorFrames / 2);
    else if (pxPerSec < 45.0)
        majorFrames *= 2;
    else if (pxPerSec < 20.0)
        majorFrames *= 5;
    const std::int64_t minorFrames = std::max<std::int64_t>(1, majorFrames / 4);
    return {majorFrames, minorFrames};
}

QString formatTimecode(TimeTicks ticks, RationalFps fps)
{
    const std::int64_t totalFrames = std::max<std::int64_t>(0, frame_from_ticks(ticks, fps));
    const std::int64_t fpsInt = std::max<std::int64_t>(1, static_cast<std::int64_t>(std::llround(fps.value())));
    const std::int64_t ff = totalFrames % fpsInt;
    const std::int64_t totalSec = totalFrames / fpsInt;
    const std::int64_t ss = totalSec % 60;
    const std::int64_t mm = (totalSec / 60) % 60;
    const std::int64_t hh = totalSec / 3600;
    return QString("%1:%2:%3:%4")
        .arg(hh)
        .arg(mm, 2, 10, QLatin1Char('0'))
        .arg(ss, 2, 10, QLatin1Char('0'))
        .arg(ff, 2, 10, QLatin1Char('0'));
}

QString formatRulerTick(TimeTicks ticks, RationalFps fps, bool showFrames)
{
    const std::int64_t frames = frame_from_ticks(ticks, fps);
    const std::int64_t fpsInt = std::max<std::int64_t>(1, static_cast<std::int64_t>(std::llround(fps.value())));
    if (showFrames && (frames % fpsInt) != 0)
        return QString("%1f").arg(frames % fpsInt, 2, 10, QLatin1Char('0'));
    const std::int64_t sec = frames / fpsInt;
    if (sec >= 60)
        return QString("%1:%2s").arg(sec / 60).arg(sec % 60, 2, 10, QLatin1Char('0'));
    return QString("%1s").arg(sec, 2, 10, QLatin1Char('0'));
}

IconId layerTypeIcon(LayerKind kind)
{
    switch (kind) {
    case LayerKind::Precomp: return IconId::Comp;
    case LayerKind::Solid: return IconId::Solid;
    case LayerKind::Null: return IconId::Null;
    case LayerKind::Text: return IconId::Text;
    case LayerKind::Shape: return IconId::ShapeStar;
    case LayerKind::Adjustment: return IconId::Adjustment;
    case LayerKind::Camera3D: return IconId::Camera;
    case LayerKind::Light3D: return IconId::Layer3D;
    case LayerKind::Footage:
    default:
        return IconId::Footage;
    }
}

QString revealedPropertiesSummary(const LayerState& layer, StudioSession::Reveal reveal, TimeTicks time)
{
    using Reveal = StudioSession::Reveal;
    QStringList details;
    const auto show = [&](const QString& name, const AnimatedProperty& property) {
        const auto value = evaluate_property(property, time);
        QString formatted;
        if (const auto* number = std::get_if<double>(&value))
            formatted = QString::number(*number, 'g', 5);
        if (const auto* vector = std::get_if<glm::dvec3>(&value))
            formatted = QString("%1, %2, %3").arg(vector->x, 0, 'f', 1).arg(vector->y, 0, 'f', 1).arg(vector->z, 0, 'f', 1);
        details << (formatted.isEmpty() ? name : name + "  " + formatted);
    };
    const auto& t = layer.transform;
    static const LayerTransform defaults;
    const auto property = [&](Reveal filter, const QString& name, const AnimatedProperty& current,
                              const PropValue& defaultValue) {
        if (reveal == filter || (reveal == Reveal::Animated && current.is_animated())
            || (reveal == Reveal::Modified && (current.is_animated() || current.expression_enabled
                                               || current.base_value != defaultValue)))
            show(name, current);
    };
    property(Reveal::Position, "Position", t.position, defaults.position.base_value);
    property(Reveal::Scale, "Scale", t.scale, defaults.scale.base_value);
    property(Reveal::Rotation, "Rotation", t.rotation_z, defaults.rotation_z.base_value);
    if (layer.three_d) {
        property(Reveal::Rotation, "Orientation", t.orientation, defaults.orientation.base_value);
        property(Reveal::Rotation, "X Rotation", t.rotation_x, defaults.rotation_x.base_value);
        property(Reveal::Rotation, "Y Rotation", t.rotation_y, defaults.rotation_y.base_value);
    }
    property(Reveal::Opacity, "Opacity", layer.opacity, 100.0);
    property(Reveal::Anchor, "Anchor Point", t.anchor_point, defaults.anchor_point.base_value);
    for (const auto& mask : layer.masks) {
        if (reveal == Reveal::Masks || reveal == Reveal::Modified
            || (reveal == Reveal::Animated && !mask.shape_keyframes.empty()))
            details << QString::fromStdString(mask.name);
        if (reveal == Reveal::Animated) {
            for (const auto* prop : {&mask.feather, &mask.expansion, &mask.opacity})
                if (prop->is_animated())
                    show(QString::fromStdString(mask.name + " " + prop->match_name.substr(prop->match_name.rfind('.') + 1)), *prop);
        }
    }
    for (const auto& effect : layer.effects) {
        if (reveal == Reveal::Effects || reveal == Reveal::Modified)
            details << QString::fromStdString(effect.name);
        if (reveal == Reveal::Animated)
            for (const auto& param : effect.parameters)
                if (param.is_animated())
                    show(QString::fromStdString(param.match_name), param);
    }
    return details.join("   \u00b7   ");
}

class LayerEdit final : public ICommand {
public:
    LayerEdit(EntityId comp, LayerState before, LayerState after, EntityId mergeId = kInvalidEntityId)
        : comp_(comp), merge_(mergeId), before_(std::move(before)), after_(std::move(after)) {}

    void apply(ProjectState& project) override { replace(project, after_); }
    void revert(ProjectState& project) override { replace(project, before_); }

    bool try_merge(const ICommand& next) noexcept override
    {
        const auto* edit = dynamic_cast<const LayerEdit*>(&next);
        if (edit == nullptr || !is_valid_entity_id(merge_) || edit->merge_ != merge_
            || edit->comp_ != comp_ || edit->after_.id != after_.id)
            return false;
        after_ = edit->after_;
        return true;
    }

private:
    void replace(ProjectState& project, const LayerState& replacement) const
    {
        auto comp = std::ranges::find(project.comps, comp_, &CompState::id);
        if (comp == project.comps.end())
            return;
        auto it = std::ranges::find(comp->layers, replacement.id, &LayerState::id);
        if (it != comp->layers.end())
            *it = replacement;
    }

    EntityId comp_;
    EntityId merge_;
    LayerState before_;
    LayerState after_;
};

class WorkAreaEdit final : public ICommand {
public:
    WorkAreaEdit(EntityId comp, TimeTicks beforeStart, TimeTicks beforeEnd,
                 TimeTicks afterStart, TimeTicks afterEnd)
        : comp_(comp), beforeStart_(beforeStart), beforeEnd_(beforeEnd),
          afterStart_(afterStart), afterEnd_(afterEnd) {}

    void apply(ProjectState& project) override { assign(project, afterStart_, afterEnd_); }
    void revert(ProjectState& project) override { assign(project, beforeStart_, beforeEnd_); }
    bool try_merge(const ICommand&) noexcept override { return false; }

private:
    void assign(ProjectState& project, TimeTicks s, TimeTicks e) const
    {
        auto comp = std::ranges::find(project.comps, comp_, &CompState::id);
        if (comp != project.comps.end()) {
            comp->work_area_start = s;
            comp->work_area_end = e;
        }
    }

    EntityId comp_;
    TimeTicks beforeStart_, beforeEnd_;
    TimeTicks afterStart_, afterEnd_;
};

void collectLayerKeyTimes(const LayerState& layer, std::vector<TimeTicks>& times)
{
    const auto add = [&times](const AnimatedProperty& property) {
        for (const auto& key : property.keyframes)
            times.push_back(key.time);
    };
    const auto& t = layer.transform;
    for (const auto* property : {&layer.opacity, &t.position, &t.scale, &t.anchor_point,
                                 &t.orientation, &t.rotation_x, &t.rotation_y, &t.rotation_z})
        add(*property);
    for (const auto& mask : layer.masks) {
        add(mask.feather);
        add(mask.expansion);
        add(mask.opacity);
        for (const auto& key : mask.shape_keyframes)
            times.push_back(key.time);
    }
    for (const auto& effect : layer.effects)
        for (const auto& property : effect.parameters)
            add(property);
    for (const auto& modifier : layer.modifiers)
        for (const auto& property : modifier.parameters)
            add(property);
    std::ranges::sort(times);
    times.erase(std::unique(times.begin(), times.end()), times.end());
}

AnimatedProperty* findMutableProperty(LayerState& layer, EntityId propertyId)
{
    auto& t = layer.transform;
    for (auto* p : {&t.anchor_point, &t.position, &t.scale, &t.orientation,
                    &t.rotation_x, &t.rotation_y, &t.rotation_z, &layer.opacity}) {
        if (p->id == propertyId)
            return p;
    }
    for (auto& mask : layer.masks) {
        for (auto* p : {&mask.feather, &mask.opacity, &mask.expansion})
            if (p->id == propertyId)
                return p;
    }
    for (auto& fx : layer.effects) {
        for (auto& param : fx.parameters)
            if (param.id == propertyId)
                return &param;
    }
    return nullptr;
}

const AnimatedProperty* findConstProperty(const LayerState& layer, EntityId propertyId)
{
    const auto& t = layer.transform;
    for (const auto* p : {&t.anchor_point, &t.position, &t.scale, &t.orientation,
                          &t.rotation_x, &t.rotation_y, &t.rotation_z, &layer.opacity}) {
        if (p->id == propertyId)
            return p;
    }
    for (const auto& mask : layer.masks) {
        for (const auto* p : {&mask.feather, &mask.opacity, &mask.expansion})
            if (p->id == propertyId)
                return p;
    }
    for (const auto& fx : layer.effects) {
        for (const auto& param : fx.parameters)
            if (param.id == propertyId)
                return &param;
    }
    return nullptr;
}

struct DisplayRow {
    enum class Kind { Layer, Group, Property };
    Kind kind{Kind::Layer};
    int layerIndex{-1};
    EntityId layerId{kInvalidEntityId};
    EntityId propertyId{kInvalidEntityId};
    QString groupKey;
    QString label;
    QString unitSuffix;
    double scrubStep{1.0};
    double minVal{-1.0e7};
    double maxVal{1.0e7};
    int indent{0};
    bool is3DProp{false};
};

} // namespace

struct TimelineWidget::Impl final : QObject {
    explicit Impl(TimelineWidget& widget, StudioSession& studio)
        : QObject(&widget), view(widget), session(studio), scroll(Qt::Vertical, &widget), details(&widget)
    {
        view.setMinimumSize(640, 150);
        view.setFocusPolicy(Qt::StrongFocus);
        view.setMouseTracking(true);
        view.setAccessibleName("Composition timeline");
        view.setObjectName("timeline-tracks");
        view.setAttribute(Qt::WA_OpaquePaintEvent);
        view.installEventFilter(this);

        scroll.setObjectName("timeline-row-scroll");
        scroll.setAccessibleName("Timeline rows");
        scroll.setFocusPolicy(Qt::NoFocus);
        scroll.setSingleStep(kTimelineRowHeight);

        // Hidden / accessible summary label preserving studio_test.cpp contract
        details.setObjectName("timeline-revealed-properties");
        details.setVisible(false);

        const auto saved = QSettings().value(kColumnsSettingsKey).toList();
        if (saved.size() == kColCount) {
            for (int i = 0; i < kColCount; ++i)
                widths[static_cast<std::size_t>(i)] =
                    std::clamp(saved[i].toInt(), kMinWidths[static_cast<std::size_t>(i)], 360);
        }

        uiMicro = uiFont(kSmallFontPx - 1);
        uiSmall = uiFont(kSmallFontPx);
        uiRegular = uiFont(kFontPx);
        uiBold = uiFont(kFontPx, QFont::DemiBold);
        mono = monoFont(kFontPx);
        timecodeFont = monoFont(kTimecodeFontPx, QFont::DemiBold);

        updateScene();
        connect(&scroll, &QScrollBar::valueChanged, &view, QOverload<>::of(&QWidget::update));
        connect(&session, &StudioSession::sceneChanged, this, &Impl::updateScene);
        connect(&session, &StudioSession::selectionChanged, this, [this] {
            rebuildRows();
            updateDetailsLabel();
            view.update();
        });
        connect(&session, &StudioSession::propertySelectionChanged, &view, QOverload<>::of(&QWidget::update));
        connect(&session, &StudioSession::timeChanged, this, [this] {
            updateDetailsLabel();
            view.update();
        });
        connect(&session, &StudioSession::revealChanged, this, [this] {
            rebuildRows();
            updateDetailsLabel();
            view.update();
        });
    }

    int trackStart() const
    {
        return std::accumulate(widths.begin(), widths.end(), 0);
    }

    int rightEdge() const
    {
        return std::max(trackStart() + 120, view.width() - (scroll.isVisible() ? kScrollbarWidth : 0));
    }

    int colLeft(int col) const
    {
        int x = 0;
        for (int i = 0; i < col && i < kColCount; ++i)
            x += widths[static_cast<std::size_t>(i)];
        return x;
    }

    int colRight(int col) const
    {
        return colLeft(col) + widths[static_cast<std::size_t>(std::clamp(col, 0, kColCount - 1))];
    }

    int colAt(int x) const
    {
        int cursor = 0;
        for (int i = 0; i < kColCount; ++i) {
            cursor += widths[static_cast<std::size_t>(i)];
            if (x < cursor)
                return i;
        }
        return -1;
    }

    int dividerAt(int x) const
    {
        int cursor = 0;
        for (int i = 0; i < kColCount; ++i) {
            cursor += widths[static_cast<std::size_t>(i)];
            // Allow dragging name, mode, matte, parent, and switch group edge dividers
            const bool resizable = (i == kColName || i == kCol3D || i == kColMode || i == kColMatte || i == kColParent);
            if (resizable && std::abs(x - cursor) <= 4)
                return i;
        }
        return -1;
    }

    int timeToX(TimeTicks time) const
    {
        const int left = trackStart() + 6;
        const int span = std::max(1, rightEdge() - left - 12);
        const TimeTicks range = std::max<TimeTicks>(1, viewEnd - viewStart);
        const double frac = static_cast<double>(time - viewStart) / static_cast<double>(range);
        return left + static_cast<int>(std::llround(frac * static_cast<double>(span)));
    }

    TimeTicks xToTime(int x, bool snapToFrame = true) const
    {
        const int left = trackStart() + 6;
        const int span = std::max(1, rightEdge() - left - 12);
        const double frac = static_cast<double>(x - left) / static_cast<double>(span);
        const TimeTicks raw = viewStart + static_cast<TimeTicks>(std::llround(frac * static_cast<double>(viewEnd - viewStart)));
        const TimeTicks clamped = std::clamp<TimeTicks>(raw, 0, comp->duration);
        if (!snapToFrame)
            return clamped;
        return ticks_from_frame(frame_from_ticks(clamped, comp->frame_rate), comp->frame_rate);
    }

    void setViewRange(TimeTicks start, TimeTicks end)
    {
        if (!comp)
            return;
        const TimeTicks minSpan = std::max<TimeTicks>(ticks_from_frame(4, comp->frame_rate), 1);
        const TimeTicks maxDur = std::max<TimeTicks>(comp->duration, minSpan);
        start = std::clamp<TimeTicks>(start, 0, std::max<TimeTicks>(0, maxDur - minSpan));
        end = std::clamp<TimeTicks>(end, start + minSpan, maxDur);
        if (start == viewStart && end == viewEnd)
            return;
        viewStart = start;
        viewEnd = end;
        if (auto* graph = qobject_cast<GraphEditorWidget*>(graphWidget))
            graph->setExternalTimeRange(viewStart, viewEnd);
        emit view.viewRangeChanged(viewStart, viewEnd);
        view.update();
    }

    void zoomTimeline(double factor, double anchorFraction)
    {
        if (!comp || factor <= 0.0)
            return;
        const double curSpan = static_cast<double>(std::max<TimeTicks>(1, viewEnd - viewStart));
        const double anchor = static_cast<double>(viewStart) + curSpan * std::clamp(anchorFraction, 0.0, 1.0);
        const double nextSpan = std::clamp(curSpan * factor,
                                           static_cast<double>(ticks_from_frame(6, comp->frame_rate)),
                                           static_cast<double>(std::max<TimeTicks>(1, comp->duration)));
        TimeTicks nextStart = static_cast<TimeTicks>(std::llround(anchor - nextSpan * anchorFraction));
        TimeTicks nextEnd = nextStart + static_cast<TimeTicks>(std::llround(nextSpan));
        if (nextStart < 0) {
            nextEnd -= nextStart;
            nextStart = 0;
        }
        if (nextEnd > comp->duration) {
            nextStart = std::max<TimeTicks>(0, nextStart - (nextEnd - comp->duration));
            nextEnd = comp->duration;
        }
        setViewRange(nextStart, nextEnd);
    }

    void layoutChildWidgets()
    {
        const int totalH = static_cast<int>(rows.size()) * kTimelineRowHeight;
        const int availH = std::max(0, view.height() - kHeaderTotal);
        scroll.setGeometry(view.width() - kScrollbarWidth, kHeaderTotal, kScrollbarWidth, availH);
        scroll.setPageStep(std::max(kTimelineRowHeight, availH));
        scroll.setRange(0, std::max(0, totalH - availH));
        scroll.setVisible(scroll.maximum() > 0 || rows.size() > 8);

        if (graphWidget) {
            const int split = trackStart();
            const int rEdge = rightEdge();
            graphWidget->setGeometry(split, kHeaderTotal, std::max(0, rEdge - split), availH);
            graphWidget->setVisible(graphVisible);
        }
        emit view.trackSplitChanged(trackStart());
    }

    void updateScene()
    {
        const EntityId prevComp = comp ? comp->id : kInvalidEntityId;
        comp = session.snapshot();
        if (!comp)
            return;
        if (comp->id != prevComp || viewEnd <= viewStart || viewEnd > comp->duration) {
            viewStart = 0;
            viewEnd = std::max<TimeTicks>(1, comp->duration);
            if (auto* graph = qobject_cast<GraphEditorWidget*>(graphWidget))
                graph->setExternalTimeRange(viewStart, viewEnd);
            emit view.viewRangeChanged(viewStart, viewEnd);
        }
        layerKeys.clear();
        layerKeys.resize(comp->layers.size());
        for (std::size_t i = 0; i < comp->layers.size(); ++i)
            collectLayerKeyTimes(comp->layers[i], layerKeys[i]);

        rebuildRows();
        updateDetailsLabel();
        layoutChildWidgets();
        view.update();
    }

    void updateDetailsLabel()
    {
        if (!comp) {
            details.clear();
            return;
        }
        const auto it = std::ranges::find(comp->layers, session.selectedLayer(), &LayerState::id);
        if (it == comp->layers.end() || session.reveal() == StudioSession::Reveal::None) {
            details.clear();
            return;
        }
        details.setText(revealedPropertiesSummary(*it, session.reveal(), session.playhead()));
    }

    void appendPropertyRow(int layerIdx, const LayerState& layer, const AnimatedProperty& prop,
                           const QString& label, const QString& suffix, double step,
                           double minV, double maxV, int indent)
    {
        DisplayRow row;
        row.kind = DisplayRow::Kind::Property;
        row.layerIndex = layerIdx;
        row.layerId = layer.id;
        row.propertyId = prop.id;
        row.label = label;
        row.unitSuffix = suffix;
        row.scrubStep = step;
        row.minVal = minV;
        row.maxVal = maxV;
        row.indent = indent;
        row.is3DProp = layer.three_d;
        rows.push_back(std::move(row));
    }

    void rebuildRows()
    {
        rows.clear();
        if (!comp)
            return;

        static const LayerTransform defaults;
        const auto reveal = session.reveal();
        const QString query = searchFilter.trimmed();

        for (int i = 0; i < static_cast<int>(comp->layers.size()); ++i) {
            const auto& layer = comp->layers[static_cast<std::size_t>(i)];
            if (shyMaster && layer.shy)
                continue;
            if (!query.isEmpty()) {
                bool matched = QString::fromStdString(layer.name).contains(query, Qt::CaseInsensitive);
                if (!matched) {
                    for (const auto& fx : layer.effects)
                        if (QString::fromStdString(fx.name).contains(query, Qt::CaseInsensitive))
                            matched = true;
                }
                if (!matched)
                    continue;
            }

            DisplayRow lr;
            lr.kind = DisplayRow::Kind::Layer;
            lr.layerIndex = i;
            lr.layerId = layer.id;
            lr.label = QString::fromStdString(layer.name);
            rows.push_back(std::move(lr));

            const bool isExpanded = expandedLayers.contains(layer.id);
            const bool isSelected = session.isLayerSelected(layer.id);
            const bool hasReveal = isSelected && reveal != StudioSession::Reveal::None;

            if (isExpanded) {
                const QString txKey = QString::number(layer.id) + ":Transform";
                DisplayRow txGroup;
                txGroup.kind = DisplayRow::Kind::Group;
                txGroup.layerIndex = i;
                txGroup.layerId = layer.id;
                txGroup.groupKey = txKey;
                txGroup.label = "Transform";
                txGroup.indent = 1;
                rows.push_back(std::move(txGroup));

                if (!collapsedGroups.contains(txKey)) {
                    const auto& t = layer.transform;
                    appendPropertyRow(i, layer, t.anchor_point, "Anchor Point", "", 1.0, -50000, 50000, 2);
                    appendPropertyRow(i, layer, t.position, "Position", "", 1.0, -50000, 50000, 2);
                    appendPropertyRow(i, layer, t.scale, "Scale", "%", 0.5, -10000, 10000, 2);
                    if (layer.three_d) {
                        appendPropertyRow(i, layer, t.orientation, "Orientation", "\u00b0", 0.5, -36000, 36000, 2);
                        appendPropertyRow(i, layer, t.rotation_x, "X Rotation", "\u00b0", 0.5, -36000, 36000, 2);
                        appendPropertyRow(i, layer, t.rotation_y, "Y Rotation", "\u00b0", 0.5, -36000, 36000, 2);
                    }
                    appendPropertyRow(i, layer, t.rotation_z, "Rotation", "\u00b0", 0.5, -36000, 36000, 2);
                    appendPropertyRow(i, layer, layer.opacity, "Opacity", "%", 0.5, 0.0, 100.0, 2);
                }

                if (!layer.masks.empty()) {
                    const QString mKey = QString::number(layer.id) + ":Masks";
                    DisplayRow mg;
                    mg.kind = DisplayRow::Kind::Group;
                    mg.layerIndex = i;
                    mg.layerId = layer.id;
                    mg.groupKey = mKey;
                    mg.label = "Masks";
                    mg.indent = 1;
                    rows.push_back(std::move(mg));
                    if (!collapsedGroups.contains(mKey)) {
                        for (const auto& mask : layer.masks) {
                            appendPropertyRow(i, layer, mask.feather,
                                              QString::fromStdString(mask.name) + " Feather", "px", 0.5, 0, 2000, 2);
                            appendPropertyRow(i, layer, mask.opacity,
                                              QString::fromStdString(mask.name) + " Opacity", "%", 0.5, 0, 100, 2);
                            appendPropertyRow(i, layer, mask.expansion,
                                              QString::fromStdString(mask.name) + " Expansion", "px", 0.5, -2000, 2000, 2);
                        }
                    }
                }

                if (!layer.effects.empty()) {
                    const QString eKey = QString::number(layer.id) + ":Effects";
                    DisplayRow eg;
                    eg.kind = DisplayRow::Kind::Group;
                    eg.layerIndex = i;
                    eg.layerId = layer.id;
                    eg.groupKey = eKey;
                    eg.label = "Effects";
                    eg.indent = 1;
                    rows.push_back(std::move(eg));
                    if (!collapsedGroups.contains(eKey)) {
                        for (const auto& fx : layer.effects) {
                            const QString fxName = QString::fromStdString(fx.name);
                            for (const auto& param : fx.parameters) {
                                if (std::holds_alternative<double>(param.base_value)) {
                                    QString pName = QString::fromStdString(param.match_name);
                                    appendPropertyRow(i, layer, param, fxName + " \u203a " + pName,
                                                      "", 0.1, -10000, 10000, 2);
                                }
                            }
                        }
                    }
                }
            } else if (hasReveal) {
                using Reveal = StudioSession::Reveal;
                const auto& t = layer.transform;
                const auto maybeAdd = [&](Reveal filter, const AnimatedProperty& prop,
                                          const PropValue& defVal, const QString& label,
                                          const QString& suffix, double step, double minV, double maxV) {
                    const bool match = (reveal == filter)
                        || (reveal == Reveal::Animated && prop.is_animated())
                        || (reveal == Reveal::Modified && (prop.is_animated() || prop.expression_enabled
                                                           || prop.base_value != defVal));
                    if (match)
                        appendPropertyRow(i, layer, prop, label, suffix, step, minV, maxV, 1);
                };
                maybeAdd(Reveal::Anchor, t.anchor_point, defaults.anchor_point.base_value, "Anchor Point", "", 1.0, -50000, 50000);
                maybeAdd(Reveal::Position, t.position, defaults.position.base_value, "Position", "", 1.0, -50000, 50000);
                maybeAdd(Reveal::Scale, t.scale, defaults.scale.base_value, "Scale", "%", 0.5, -10000, 10000);
                if (layer.three_d) {
                    maybeAdd(Reveal::Rotation, t.orientation, defaults.orientation.base_value, "Orientation", "\u00b0", 0.5, -36000, 36000);
                    maybeAdd(Reveal::Rotation, t.rotation_x, defaults.rotation_x.base_value, "X Rotation", "\u00b0", 0.5, -36000, 36000);
                    maybeAdd(Reveal::Rotation, t.rotation_y, defaults.rotation_y.base_value, "Y Rotation", "\u00b0", 0.5, -36000, 36000);
                }
                maybeAdd(Reveal::Rotation, t.rotation_z, defaults.rotation_z.base_value, "Rotation", "\u00b0", 0.5, -36000, 36000);
                maybeAdd(Reveal::Opacity, layer.opacity, PropValue(100.0), "Opacity", "%", 0.5, 0.0, 100.0);

                if (reveal == Reveal::Masks || reveal == Reveal::Animated || reveal == Reveal::Modified) {
                    for (const auto& mask : layer.masks) {
                        for (const auto& [p, n, u] : std::array<std::tuple<const AnimatedProperty*, QString, QString>, 3>{
                                 {{&mask.feather, "Feather", "px"}, {&mask.opacity, "Opacity", "%"}, {&mask.expansion, "Expansion", "px"}}}) {
                            if (reveal == Reveal::Masks || p->is_animated())
                                appendPropertyRow(i, layer, *p, QString::fromStdString(mask.name) + " " + n, u, 0.5, -2000, 2000, 1);
                        }
                    }
                }
                if (reveal == Reveal::Effects || reveal == Reveal::Animated || reveal == Reveal::Modified) {
                    for (const auto& fx : layer.effects) {
                        for (const auto& param : fx.parameters) {
                            if (!std::holds_alternative<double>(param.base_value))
                                continue;
                            if (reveal == Reveal::Effects || param.is_animated())
                                appendPropertyRow(i, layer, param,
                                                  QString::fromStdString(fx.name) + " \u203a " + QString::fromStdString(param.match_name),
                                                  "", 0.1, -10000, 10000, 1);
                        }
                    }
                }
            }
        }
        layoutChildWidgets();
    }

    int rowAtY(int y) const
    {
        if (y < kHeaderTotal)
            return -1;
        const int idx = (y - kHeaderTotal + scroll.value()) / kTimelineRowHeight;
        return (idx >= 0 && idx < static_cast<int>(rows.size())) ? idx : -1;
    }

    int rowTopY(int rowIdx) const
    {
        return kHeaderTotal + rowIdx * kTimelineRowHeight - scroll.value();
    }

    int findRowForLayer(int layerIdx) const
    {
        for (int i = 0; i < static_cast<int>(rows.size()); ++i)
            if (rows[static_cast<std::size_t>(i)].kind == DisplayRow::Kind::Layer
                && rows[static_cast<std::size_t>(i)].layerIndex == layerIdx)
                return i;
        return -1;
    }

    void commitLayerEdit(const LayerState& before, LayerState after, EntityId mergeId = kInvalidEntityId)
    {
        if (!comp || before == after)
            return;
        session.execute(std::make_unique<LayerEdit>(comp->id, before, std::move(after), mergeId));
    }

    void toggleStopwatch(int layerIdx, EntityId propId)
    {
        if (!comp || layerIdx < 0 || layerIdx >= static_cast<int>(comp->layers.size()))
            return;
        const auto& before = comp->layers[static_cast<std::size_t>(layerIdx)];
        if (before.locked)
            return;
        auto after = before;
        auto* prop = findMutableProperty(after, propId);
        if (!prop)
            return;
        const TimeTicks t = session.playhead();
        if (prop->keyframes.empty()) {
            prop->keyframes.push_back(Keyframe{t, evaluate_property_value_only(*prop, t)});
        } else {
            prop->base_value = evaluate_property_value_only(*prop, t);
            prop->keyframes.clear();
        }
        commitLayerEdit(before, std::move(after));
    }

    void toggleKeyframeAtPlayhead(int layerIdx, EntityId propId)
    {
        if (!comp || layerIdx < 0 || layerIdx >= static_cast<int>(comp->layers.size()))
            return;
        const auto& before = comp->layers[static_cast<std::size_t>(layerIdx)];
        if (before.locked)
            return;
        auto after = before;
        auto* prop = findMutableProperty(after, propId);
        if (!prop)
            return;
        const TimeTicks t = session.playhead();
        auto it = std::ranges::lower_bound(prop->keyframes, t, {}, &Keyframe::time);
        if (it != prop->keyframes.end() && it->time == t) {
            if (prop->keyframes.size() == 1)
                prop->base_value = it->value;
            prop->keyframes.erase(it);
        } else {
            prop->keyframes.insert(it, Keyframe{t, evaluate_property_value_only(*prop, t)});
        }
        commitLayerEdit(before, std::move(after));
    }

    void jumpPropertyKeyframe(int layerIdx, EntityId propId, bool next)
    {
        if (!comp || layerIdx < 0 || layerIdx >= static_cast<int>(comp->layers.size()))
            return;
        const auto* prop = findConstProperty(comp->layers[static_cast<std::size_t>(layerIdx)], propId);
        if (!prop || prop->keyframes.empty())
            return;
        const TimeTicks cur = session.playhead();
        if (next) {
            for (const auto& k : prop->keyframes)
                if (k.time > cur) {
                    session.seekExact(k.time);
                    return;
                }
        } else {
            for (auto it = prop->keyframes.rbegin(); it != prop->keyframes.rend(); ++it)
                if (it->time < cur) {
                    session.seekExact(it->time);
                    return;
                }
        }
    }

    void setPropertyComponentValue(int layerIdx, EntityId propId, int component, double newVal, EntityId mergeId)
    {
        if (!comp || layerIdx < 0 || layerIdx >= static_cast<int>(comp->layers.size()))
            return;
        const auto& before = comp->layers[static_cast<std::size_t>(layerIdx)];
        if (before.locked)
            return;
        auto after = before;
        auto* prop = findMutableProperty(after, propId);
        if (!prop)
            return;
        const TimeTicks t = session.playhead();
        PropValue val = evaluate_property_value_only(*prop, t);
        if (auto* d = std::get_if<double>(&val)) {
            *d = newVal;
        } else if (auto* v = std::get_if<glm::dvec3>(&val)) {
            if (component == 0)
                v->x = newVal;
            else if (component == 1)
                v->y = newVal;
            else if (component == 2)
                v->z = newVal;
        } else {
            return;
        }
        if (prop->keyframes.empty()) {
            prop->base_value = val;
        } else {
            auto it = std::ranges::lower_bound(prop->keyframes, t, {}, &Keyframe::time);
            if (it != prop->keyframes.end() && it->time == t)
                it->value = val;
            else
                prop->keyframes.insert(it, Keyframe{t, val});
        }
        commitLayerEdit(before, std::move(after), mergeId);
    }

    // Inline value rects for a property row (up to 3 components)
    struct ValueHitBox {
        QRect rect;
        int component{0};
        double value{0.0};
    };

    std::vector<ValueHitBox> propertyValueBoxes(const DisplayRow& row, int y) const
    {
        std::vector<ValueHitBox> boxes;
        if (!comp || row.kind != DisplayRow::Kind::Property)
            return boxes;
        const auto& layer = comp->layers[static_cast<std::size_t>(row.layerIndex)];
        const auto* prop = findConstProperty(layer, row.propertyId);
        if (!prop)
            return boxes;

        const PropValue val = evaluate_property_value_only(*prop, session.playhead());
        const int left = colLeft(kColMode) + 4;
        const int right = trackStart() - 6;
        const int avail = std::max(44, right - left);
        if (const auto* d = std::get_if<double>(&val)) {
            boxes.push_back({QRect(left, y + 1, std::min(avail, 92), kTimelineRowHeight - 2), 0, *d});
        } else if (const auto* v = std::get_if<glm::dvec3>(&val)) {
            const int comps = row.is3DProp ? 3 : 2;
            const int cw = std::clamp(avail / comps, 42, comps == 3 ? 58 : 66);
            for (int c = 0; c < comps; ++c) {
                const double cv = (c == 0) ? v->x : (c == 1) ? v->y : v->z;
                boxes.push_back({QRect(left + c * cw, y + 1, cw - 2, kTimelineRowHeight - 2), c, cv});
            }
        }
        return boxes;
    }

    void paintHeader(QPainter& p)
    {
        const int split = trackStart();
        const int rEdge = rightEdge();

        // =====================================================================
        // ROW 2: AE 2026 36px Header (Left: Stacked Timecode + Search + Master Switches | Right: Time Nav + Ruler)
        // =====================================================================
        p.fillRect(0, 0, view.width(), kTopBarHeight, kBgPanel);
        p.setPen(kBorderDivider);
        p.drawLine(0, kTopBarHeight - 1, view.width(), kTopBarHeight - 1);

        // Authentic AE Stacked 2-Line Timecode (Left: x=8..112)
        p.setFont(timecodeFont);
        p.setPen(kAccentBlue);
        const QString tc = formatTimecode(session.playhead(), comp->frame_rate);
        p.drawText(QRect(8, 2, 104, 19), Qt::AlignVCenter | Qt::AlignLeft, tc);

        p.setFont(uiMicro);
        p.setPen(kTextMuted);
        const std::int64_t frameNum = frame_from_ticks(session.playhead(), comp->frame_rate);
        const QString frameText = QString("%1 (%2 fps)")
                                      .arg(frameNum, 5, 10, QLatin1Char('0'))
                                      .arg(comp->frame_rate.value(), 0, 'f', 2);
        p.drawText(QRect(8, 20, 104, 14), Qt::AlignVCenter | Qt::AlignLeft, frameText);

        // AE Master Timeline Switches right before embedded Graph Editor button (split - 28):
        // [Shy] [Frame Blend] [Motion Blur] | [Graph Editor QToolButton]
        const int gx = std::max(120, split - 28);
        p.setPen(QColor("#454545"));
        p.drawLine(gx - 5, 10, gx - 5, 26);

        motionBlurMasterRect = QRect(gx - 26, 8, 18, 20);
        frameBlendMasterRect = QRect(gx - 46, 8, 18, 20);
        shyMasterRect = QRect(gx - 66, 8, 18, 20);

        const auto drawMasterSwitch = [&](const QRect& r, IconId id, bool active) {
            if (active) {
                p.setRenderHint(QPainter::Antialiasing, true);
                p.setPen(QColor("#2c2c2c"));
                p.setBrush(QColor("#202020"));
                p.drawRoundedRect(r, 2.5, 2.5);
                p.setRenderHint(QPainter::Antialiasing, false);
                p.setBrush(Qt::NoBrush);
            }
            drawIcon(p, id, QRectF(r).adjusted(2.5, 3.5, -2.5, -3.5),
                     active ? kAccentBlue : kTextSecondary, active);
        };
        drawMasterSwitch(shyMasterRect, IconId::Shy, shyMaster);
        drawMasterSwitch(frameBlendMasterRect, IconId::FrameBlend, frameBlendMaster);
        drawMasterSwitch(motionBlurMasterRect, IconId::MotionBlur, motionBlurMaster);

        // Right side of Row 2: Top Time Navigator Bar (y=0..12) + Time Ruler (y=12..36)
        p.save();
        p.setClipRect(split, 0, std::max(0, rEdge - split), kTopBarHeight);
        p.fillRect(split, 0, rEdge - split, kTopBarHeight, kBgPanel);

        // 1. Time Navigator Bar (y = 2..10)
        const int navX = split + 6;
        const int navW = std::max(24, rEdge - split - 12);
        p.fillRect(navX, 2, navW, 8, QColor("#222222"));
        p.setPen(QColor("#1a1a1a"));
        p.drawLine(navX, 2, navX + navW - 1, 2);
        const double dur = static_cast<double>(std::max<TimeTicks>(1, comp->duration));
        const int zL = navX + static_cast<int>(std::llround((static_cast<double>(viewStart) / dur) * navW));
        const int zR = navX + static_cast<int>(std::llround((static_cast<double>(viewEnd) / dur) * navW));
        const int pillW = std::max(14, zR - zL);
        p.fillRect(zL, 2, pillW, 8, QColor("#505050"));
        p.setPen(QColor("#6b6b6b"));
        p.drawLine(zL, 2, zL + pillW - 1, 2);
        // Subtle end-cap grips
        p.fillRect(zL, 2, 4, 8, QColor("#7c7c7c"));
        p.fillRect(zL + pillW - 4, 2, 4, 8, QColor("#7c7c7c"));
        // Subtle separator between Time Navigator and Time Ruler
        p.setPen(QColor("#262626"));
        p.drawLine(split, kTimeNavHeight, rEdge, kTimeNavHeight);

        // 2. Time Ruler (y = 13..35)
        const TimeTicks span = std::max<TimeTicks>(1, viewEnd - viewStart);
        const double fps = std::max(1.0, comp->frame_rate.value());
        const double visibleSeconds = static_cast<double>(span) / static_cast<double>(kTicksPerSecond);
        const int pixelW = std::max(1, rEdge - split - 18);
        const double pxPerSec = static_cast<double>(pixelW) / std::max(0.01, visibleSeconds);
        const auto [majorFrames, minorFrames] = computeRulerSteps(pxPerSec, fps);

        const std::int64_t startF = frame_from_ticks(viewStart, comp->frame_rate);
        const std::int64_t endF = frame_from_ticks(viewEnd, comp->frame_rate) + 1;
        const std::int64_t firstF = (startF / minorFrames) * minorFrames;

        p.setFont(uiSmall);
        for (std::int64_t f = firstF; f <= endF; f += minorFrames) {
            const TimeTicks t = ticks_from_frame(f, comp->frame_rate);
            const int x = timeToX(t);
            if (x < split - 2 || x > rEdge + 2)
                continue;
            const bool isMajor = (f % majorFrames) == 0;
            p.setPen(isMajor ? QColor("#6e6e6e") : QColor("#494949"));
            p.drawLine(x, isMajor ? 24 : 29, x, kTopBarHeight - 1);
            if (isMajor) {
                p.setPen(QColor("#9e9e9e"));
                p.drawText(x + 3, 22, formatRulerTick(t, comp->frame_rate, majorFrames < static_cast<std::int64_t>(fps)));
            }
        }

        // Authentic AE CTI Playhead Pentagon inside Time Ruler
        const int ctiX = timeToX(session.playhead());
        if (ctiX >= split - 6 && ctiX <= rEdge + 6) {
            QPainterPath head;
            head.moveTo(ctiX - 5, 14);
            head.lineTo(ctiX + 5, 14);
            head.lineTo(ctiX + 5, 21);
            head.lineTo(ctiX, 26);
            head.lineTo(ctiX - 5, 21);
            head.closeSubpath();
            p.setRenderHint(QPainter::Antialiasing, true);
            p.fillPath(head, kAccentBlue);
            p.setPen(QColor("#a4caff"));
            p.drawPath(head);
            p.setRenderHint(QPainter::Antialiasing, false);
            p.setPen(kAccentBlue);
            p.drawLine(ctiX, 26, ctiX, kTopBarHeight - 1);
        }
        p.restore();

        // Vertical hairline separating Left Header from Time Navigator/Ruler
        p.setPen(kBorderDivider);
        p.drawLine(split, 0, split, kHeaderTotal - 1);

        // =====================================================================
        // ROW 3: Column Headers (Left) + AE Work Area Bar (Right) (y = 36..56)
        // =====================================================================
        const int hy = kTopBarHeight;
        p.fillRect(0, hy, view.width(), kColHeaderHeight, kBgPanel);
        p.setPen(kBorderDivider);
        p.drawLine(0, kHeaderTotal - 1, view.width(), kHeaderTotal - 1);

        p.setFont(uiSmall);
        const auto drawHdrIcon = [&](int col, IconId id) {
            const int cw = widths[static_cast<std::size_t>(col)];
            const QRectF r(colLeft(col) + (cw - 12) * 0.5, hy + 4.0, 12.0, 12.0);
            drawIcon(p, id, r, QColor("#9e9e9e"), false);
        };
        drawHdrIcon(kColEye, IconId::Eye);
        drawHdrIcon(kColAudio, IconId::Audio);
        drawHdrIcon(kColSolo, IconId::Solo);
        drawHdrIcon(kColLock, IconId::Lock);

        p.setPen(QColor("#a6a6a6"));
        p.drawText(QRect(colLeft(kColName) + 6, hy, widths[kColName] - 10, kColHeaderHeight),
                   Qt::AlignVCenter | Qt::AlignLeft, "#   Source Name");

        drawHdrIcon(kColShy, IconId::Shy);
        drawHdrIcon(kColCollapse, IconId::Collapse);
        drawHdrIcon(kColQuality, IconId::QualityBest);
        drawHdrIcon(kColFx, IconId::Fx);
        drawHdrIcon(kColFrameBlend, IconId::FrameBlend);
        drawHdrIcon(kColMotionBlur, IconId::MotionBlur);
        drawHdrIcon(kColAdj, IconId::Adjustment);
        drawHdrIcon(kCol3D, IconId::Layer3D);

        p.setPen(QColor("#a6a6a6"));
        p.drawText(QRect(colLeft(kColMode) + 5, hy, widths[kColMode] - 6, kColHeaderHeight),
                   Qt::AlignVCenter | Qt::AlignLeft, "Mode");
        p.drawText(QRect(colLeft(kColMatte) + 5, hy, widths[kColMatte] - 6, kColHeaderHeight),
                   Qt::AlignVCenter | Qt::AlignLeft, "Track Matte");
        p.drawText(QRect(colLeft(kColParent) + 5, hy, widths[kColParent] - 6, kColHeaderHeight),
                   Qt::AlignVCenter | Qt::AlignLeft, "Parent & Link");

        // Column separators
        p.setPen(kBorderDivider);
        for (int c : {kColLock, kColName, kCol3D, kColMode, kColMatte, kColParent}) {
            const int dx = colRight(c);
            p.drawLine(dx, hy, dx, kHeaderTotal - 1);
        }

        // Right half of Row 3: Authentic AE Work Area Bar (#282828 trough + #6e6e6e bar + bold #629ef2 bracket caps)
        p.save();
        p.setClipRect(split + 1, hy, std::max(0, rEdge - split - 1), kColHeaderHeight - 1);
        p.fillRect(split + 1, hy, std::max(0, rEdge - split - 1), kColHeaderHeight - 1, QColor("#282828"));

        const TimeTicks waStartT = (dragMode == DragMode::WorkAreaStart || dragMode == DragMode::WorkAreaEnd)
            ? dragWorkAfterStart : comp->work_area_start;
        const TimeTicks waEndT = (dragMode == DragMode::WorkAreaStart || dragMode == DragMode::WorkAreaEnd)
            ? dragWorkAfterEnd : comp->work_area_end;
        const int waL = std::clamp(timeToX(waStartT), split + 1, rEdge);
        const int waR = std::clamp(timeToX(waEndT), split + 1, rEdge);
        const int waW = std::max(12, waR - waL);

        // Work Area horizontal bar (exact AE 2026 ref0_graph1 colors: #0d0d0d frame + #a8a8a8 top bevel + #8b8b8b body)
        p.fillRect(waL, hy + 3, waW, 13, QColor("#8b8b8b"));
        p.setPen(QColor("#0d0d0d"));
        p.drawLine(waL, hy + 2, waL + waW - 1, hy + 2);
        p.drawLine(waL, hy + 16, waL + waW - 1, hy + 16);
        p.setPen(QColor("#a8a8a8"));
        p.drawLine(waL, hy + 3, waL + waW - 1, hy + 3);
        p.setPen(QColor("#747474"));
        p.drawLine(waL, hy + 15, waL + waW - 1, hy + 15);

        // Left & Right bold AE #629ef2 vertical bracket caps
        const int capR = std::max(waL + 6, waR - 6);
        p.fillRect(waL, hy + 2, 6, 15, kAccentBlue);
        p.fillRect(capR, hy + 2, 6, 15, kAccentBlue);
        // Inner vertical highlight grip lines on caps
        p.setPen(QColor("#b5d4ff"));
        p.drawLine(waL + 2, hy + 5, waL + 2, hy + 13);
        p.drawLine(capR + 3, hy + 5, capR + 3, hy + 13);

        // CTI stem passing cleanly across the Work Area row
        if (ctiX >= split && ctiX <= rEdge) {
            p.setPen(kAccentBlue);
            p.drawLine(ctiX, hy, ctiX, kHeaderTotal - 1);
        }
        p.restore();
    }

    void paintKeyframeDiamond(QPainter& p, int cx, int cy, InterpMode inMode, InterpMode outMode, bool selected)
    {
        const QColor fill = selected ? kKeyframeSelected : kKeyframeDefault;
        const QColor stroke("#1b1b1b");
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(stroke, 1.0));
        p.setBrush(fill);
        if (outMode == InterpMode::Hold) {
            p.drawRect(QRectF(cx - 3.5, cy - 3.5, 7.0, 7.0));
        } else if (inMode == InterpMode::Bezier || outMode == InterpMode::Bezier) {
            // AE hourglass shape for Easy Ease / Bezier
            QPainterPath path;
            path.moveTo(cx - 4.0, cy - 3.5);
            path.lineTo(cx + 4.0, cy - 3.5);
            path.lineTo(cx + 1.5, cy);
            path.lineTo(cx + 4.0, cy + 3.5);
            path.lineTo(cx - 4.0, cy + 3.5);
            path.lineTo(cx - 1.5, cy);
            path.closeSubpath();
            p.drawPath(path);
        } else {
            QPolygonF poly;
            poly << QPointF(cx, cy - 4.0) << QPointF(cx + 4.0, cy)
                 << QPointF(cx, cy + 4.0) << QPointF(cx - 4.0, cy);
            p.drawPolygon(poly);
        }
        p.setRenderHint(QPainter::Antialiasing, false);
    }

    void paintLayerRow(QPainter& p, const DisplayRow& row, int y)
    {
        const auto& layer = comp->layers[static_cast<std::size_t>(row.layerIndex)];
        const bool selected = session.isLayerSelected(layer.id);
        const int split = trackStart();
        const int rEdge = rightEdge();

        const QColor rowBg = selected ? kBgRowSelected : ((row.layerIndex % 2 == 0) ? kBgRowEven : kBgRowOdd);
        p.fillRect(0, y, split, kTimelineRowHeight, rowBg);

        // AV & Layer switches (crisp 12x12 filled AE icons when active, crisp 2x2 #4e4e4e dot when inactive)
        const auto drawSwitch = [&](int col, IconId id, bool active, const QColor& activeColor = kTextPrimary) {
            const int cw = widths[static_cast<std::size_t>(col)];
            const int cx = colLeft(col) + cw / 2;
            const int cy = y + kTimelineRowHeight / 2;
            if (active) {
                const QRectF r(cx - 6.0, cy - 6.0, 12.0, 12.0);
                drawIcon(p, id, r, activeColor, true);
            } else {
                p.fillRect(cx - 1, cy - 1, 2, 2, QColor("#4e4e4e"));
            }
        };

        drawSwitch(kColEye, IconId::Eye, layer.enabled, kTextPrimary);
        // Audio switch (inactive dot unless audio present)
        drawSwitch(kColAudio, IconId::Audio, false, kTextSecondary);
        drawSwitch(kColSolo, IconId::Solo, layer.solo, kAccentBlue);
        drawSwitch(kColLock, IconId::Lock, layer.locked, kTextPrimary);

        // Layer Name column: chevron + index + label color swatch + type icon + name
        int nx = colLeft(kColName) + 3;
        const int nRight = colRight(kColName) - 4;
        const bool expanded = expandedLayers.contains(layer.id);
        // Expand chevron
        p.setPen(Qt::NoPen);
        p.setBrush(kTextMuted);
        QPolygonF chev;
        if (expanded) {
            chev << QPointF(nx + 1, y + 8) << QPointF(nx + 7, y + 8) << QPointF(nx + 4, y + 13);
        } else {
            chev << QPointF(nx + 2, y + 6) << QPointF(nx + 7, y + 10) << QPointF(nx + 2, y + 14);
        }
        p.setRenderHint(QPainter::Antialiasing, true);
        p.drawPolygon(chev);
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setBrush(Qt::NoBrush);
        nx += 10;

        // Layer number
        p.setFont(uiSmall);
        p.setPen(kTextMuted);
        p.drawText(QRect(nx, y, 18, kTimelineRowHeight), Qt::AlignVCenter | Qt::AlignRight, QString::number(row.layerIndex + 1));
        nx += 22;

        // Label color swatch (AE 10x10 crisp square with distinct pastel label per layer)
        const auto labelPal = layerLabelForLayer(layer.kind, row.layerIndex);
        p.fillRect(nx, y + 5, 10, 10, labelPal.swatch);
        p.setBrush(Qt::NoBrush);
        p.setPen(QColor("#1e1e1e"));
        p.drawRect(nx, y + 5, 9, 9);
        nx += 14;

        // Layer type icon
        drawIcon(p, layerTypeIcon(layer.kind), QRectF(nx, y + 4.5, 12.0, 12.0), kTextSecondary);
        nx += 15;

        // Layer Name text
        p.setFont(selected ? uiBold : uiRegular);
        p.setPen(layer.enabled ? kTextPrimary : kTextMuted);
        const QString elidedName = p.fontMetrics().elidedText(row.label, Qt::ElideRight, std::max(20, nRight - nx));
        p.drawText(QRect(nx, y, std::max(0, nRight - nx), kTimelineRowHeight), Qt::AlignVCenter | Qt::AlignLeft, elidedName);

        // 8 AE Layer Switches
        drawSwitch(kColShy, IconId::Shy, layer.shy, kAccentBlue);
        drawSwitch(kColCollapse, IconId::Collapse, layer.collapse_transformations, kTextPrimary);
        drawSwitch(kColQuality, layer.quality == LayerQuality::Best ? IconId::QualityBest : IconId::QualityDraft,
                   true, layer.quality == LayerQuality::Best ? kTextPrimary : QColor("#d9a441"));
        drawSwitch(kColFx, IconId::Fx, layer.effects_enabled && !layer.effects.empty(), kAccentBlue);
        drawSwitch(kColFrameBlend, IconId::FrameBlend, layer.frame_blend, kTextPrimary);
        drawSwitch(kColMotionBlur, IconId::MotionBlur, layer.motion_blur, kTextPrimary);
        drawSwitch(kColAdj, IconId::Adjustment, (layer.kind == LayerKind::Adjustment), kTextPrimary);
        drawSwitch(kCol3D, IconId::Layer3D, layer.three_d, kAccentBlue);

        // Flat borderless AE dropdown cell
        p.setFont(uiSmall);
        const auto drawDropdownCell = [&](int col, const QString& text, bool active) {
            const QRect cr(colLeft(col) + 2, y + 1, widths[static_cast<std::size_t>(col)] - 4, kTimelineRowHeight - 2);
            p.setPen(active ? kTextPrimary : kTextSecondary);
            const QString el = p.fontMetrics().elidedText(text, Qt::ElideRight, std::max(10, cr.width() - 12));
            p.drawText(cr.adjusted(4, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft, el);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#7a7a7a"));
            QPolygonF tri;
            const int tx = cr.right() - 5;
            const int ty = cr.center().y();
            tri << QPointF(tx - 2.0, ty - 1.0) << QPointF(tx + 2.0, ty - 1.0) << QPointF(tx, ty + 2.0);
            p.drawPolygon(tri);
            p.setBrush(Qt::NoBrush);
        };

        const int blendIdx = std::clamp(static_cast<int>(layer.blend), 0, static_cast<int>(blendNames.size()) - 1);
        drawDropdownCell(kColMode, QString::fromLatin1(blendNames[static_cast<std::size_t>(blendIdx)]),
                         layer.blend != BlendMode::Normal);

        // Track Matte cell
        QString matteText = "None";
        if (layer.mode != TrackMatteMode::None) {
            const int mIdx = std::clamp(static_cast<int>(layer.mode), 0, static_cast<int>(matteNames.size()) - 1);
            matteText = QString::fromLatin1(matteNames[static_cast<std::size_t>(mIdx)]);
            if (is_valid_entity_id(layer.track_matte_layer_id)) {
                for (int li = 0; li < static_cast<int>(comp->layers.size()); ++li) {
                    if (comp->layers[static_cast<std::size_t>(li)].id == layer.track_matte_layer_id) {
                        matteText = QString("%1. %2").arg(li + 1).arg(matteText);
                        break;
                    }
                }
            }
        }
        drawDropdownCell(kColMatte, matteText, layer.mode != TrackMatteMode::None);

        // Parent & Link: Pick-whip + Parent dropdown
        const int px = colLeft(kColParent) + 2;
        drawIcon(p, IconId::PickWhip, QRectF(px, y + 4.0, 13.0, 13.0),
                 is_valid_entity_id(layer.parent_id) ? kAccentBlue : kTextMuted);
        QString parentText = "None";
        if (is_valid_entity_id(layer.parent_id)) {
            for (int li = 0; li < static_cast<int>(comp->layers.size()); ++li) {
                if (comp->layers[static_cast<std::size_t>(li)].id == layer.parent_id) {
                    parentText = QString("%1. %2").arg(li + 1).arg(QString::fromStdString(comp->layers[static_cast<std::size_t>(li)].name));
                    break;
                }
            }
        }
        const QRect pr(px + 16, y + 1, std::max(20, colRight(kColParent) - px - 18), kTimelineRowHeight - 2);
        p.setPen(is_valid_entity_id(layer.parent_id) ? kTextPrimary : kTextSecondary);
        p.drawText(pr.adjusted(2, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft,
                   p.fontMetrics().elidedText(parentText, Qt::ElideRight, std::max(8, pr.width() - 12)));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#7a7a7a"));
        QPolygonF ptri;
        const int ptx = pr.right() - 5;
        const int pty = pr.center().y();
        ptri << QPointF(ptx - 2.0, pty - 1.0) << QPointF(ptx + 2.0, pty - 1.0) << QPointF(ptx, pty + 2.0);
        p.drawPolygon(ptri);
        p.setBrush(Qt::NoBrush);

        // Authentic AE Full-Bleed Layer Duration Bar (when Graph Editor is hidden)
        if (!graphVisible && rEdge > split) {
            TimeTicks inT = layer.in_point;
            TimeTicks outT = layer.out_point;
            if (dragMode == DragMode::TrimIn && dragLayerId == layer.id)
                inT = dragPreviewIn;
            else if (dragMode == DragMode::TrimOut && dragLayerId == layer.id)
                outT = dragPreviewOut;
            else if (dragMode == DragMode::SlipLayer && dragLayerId == layer.id) {
                inT = dragPreviewIn;
                outT = dragPreviewOut;
            }
            const int x1 = std::clamp(timeToX(inT), split, rEdge);
            const int x2 = std::clamp(timeToX(outT), split, rEdge);
            const int barW = std::max(4, x2 - x1);
            const int barY = y + 1;
            const int barH = kTimelineRowHeight - 2;
            const QColor barFill = selected ? labelPal.barSelected : labelPal.bar;

            // Full-bleed solid pastel bar + AE 2px lighter top bevel + 1px dark bottom/side hairline
            p.fillRect(x1, barY, barW, barH, barFill);
            if (barW > 2) {
                p.fillRect(x1 + 1, barY, barW - 2, 2, barFill.lighter(118));
                p.fillRect(x1 + 1, barY + barH - 1, barW - 2, 1, barFill.darker(126));
            }
            p.setPen(QColor("#232323"));
            p.drawLine(x1, barY, x1, barY + barH - 1);
            p.drawLine(x1 + barW - 1, barY, x1 + barW - 1, barY + barH - 1);

            // Subtle in/out endpoint handle ticks on bar edges
            if (barW > 14) {
                p.fillRect(x1 + 1, barY + 2, 2, barH - 3, barFill.lighter(128));
                p.fillRect(x1 + barW - 3, barY + 2, 2, barH - 3, barFill.darker(118));
            }

            // Layer summary keyframe dots on layer bar
            if (row.layerIndex >= 0 && row.layerIndex < static_cast<int>(layerKeys.size())) {
                for (const TimeTicks kt : layerKeys[static_cast<std::size_t>(row.layerIndex)]) {
                    const int kx = timeToX(kt);
                    if (kx >= split && kx <= rEdge) {
                        const bool atPlayhead = (kt == session.playhead());
                        paintKeyframeDiamond(p, kx, y + kTimelineRowHeight / 2,
                                             InterpMode::Linear, InterpMode::Linear, atPlayhead);
                    }
                }
            }
        }
    }

    void paintGroupRow(QPainter& p, const DisplayRow& row, int y)
    {
        const int split = trackStart();
        p.fillRect(0, y, split, kTimelineRowHeight, kBgPropRow);
        const bool open = !collapsedGroups.contains(row.groupKey);
        const int gx = colLeft(kColName) + 14 * row.indent + 6;
        p.setPen(Qt::NoPen);
        p.setBrush(kTextMuted);
        QPolygonF chev;
        if (open)
            chev << QPointF(gx, y + 8) << QPointF(gx + 6, y + 8) << QPointF(gx + 3, y + 13);
        else
            chev << QPointF(gx + 1, y + 6) << QPointF(gx + 6, y + 10) << QPointF(gx + 1, y + 14);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.drawPolygon(chev);
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setBrush(Qt::NoBrush);

        p.setFont(uiSmall);
        p.setPen(kTextSecondary);
        p.drawText(QRect(gx + 10, y, std::max(20, colRight(kColName) - gx - 12), kTimelineRowHeight),
                   Qt::AlignVCenter | Qt::AlignLeft, row.label);
    }

    void paintPropertyRow(QPainter& p, const DisplayRow& row, int y)
    {
        const int split = trackStart();
        const int rEdge = rightEdge();
        const auto& layer = comp->layers[static_cast<std::size_t>(row.layerIndex)];
        const auto* prop = findConstProperty(layer, row.propertyId);
        if (!prop)
            return;

        const bool propSelected = (session.selectedLayer() == layer.id && session.selectedProperty() == row.propertyId);
        p.fillRect(0, y, split, kTimelineRowHeight, propSelected ? QColor("#374454") : kBgPropRow);

        // Leftmost AV area: Prev keyframe (<), Add/Remove keyframe diamond, Next keyframe (>)
        const TimeTicks curT = session.playhead();
        bool hasPrev = false;
        bool hasNext = false;
        bool onKey = false;
        for (const auto& k : prop->keyframes) {
            if (k.time < curT)
                hasPrev = true;
            else if (k.time > curT)
                hasNext = true;
            else
                onKey = true;
        }
        p.setFont(uiSmall);
        p.setPen(hasPrev ? kTextPrimary : kTextDisabled);
        p.drawText(QRect(colLeft(kColEye), y, widths[kColEye], kTimelineRowHeight), Qt::AlignCenter, "\u25c2");
        paintKeyframeDiamond(p, colLeft(kColAudio) + widths[kColAudio] / 2, y + kTimelineRowHeight / 2,
                             InterpMode::Linear, InterpMode::Linear, onKey);
        p.setPen(hasNext ? kTextPrimary : kTextDisabled);
        p.drawText(QRect(colLeft(kColSolo), y, widths[kColSolo], kTimelineRowHeight), Qt::AlignCenter, "\u25b8");

        // Stopwatch + Property Name
        const int px = colLeft(kColName) + 14 * row.indent + 8;
        const bool animated = !prop->keyframes.empty();
        drawIcon(p, IconId::Stopwatch, QRectF(px, y + 4.0, 13.0, 13.0),
                 animated ? kAccentBlue : kTextMuted, animated);
        p.setFont(uiSmall);
        p.setPen(propSelected ? kTextPrimary : kTextSecondary);
        p.drawText(QRect(px + 16, y, std::max(20, colLeft(kColMode) - px - 20), kTimelineRowHeight),
                   Qt::AlignVCenter | Qt::AlignLeft, row.label);

        // Authentic AE Pure #629ef2 Blue Inline Scrubbable Numeric Values
        const auto boxes = propertyValueBoxes(row, y);
        const bool multiDim = boxes.size() > 1;
        p.setFont(mono);
        for (std::size_t bi = 0; bi < boxes.size(); ++bi) {
            const auto& b = boxes[bi];
            QString txt;
            if (row.unitSuffix == "\u00b0" && !multiDim) {
                const int turns = static_cast<int>(std::trunc(b.value / 360.0));
                const double rem = std::fmod(b.value, 360.0);
                txt = QString("%1x%2%3\u00b0").arg(turns).arg(rem >= 0.0 ? "+" : "").arg(rem, 0, 'f', 1);
            } else {
                const bool showUnit = (!multiDim || bi + 1 == boxes.size());
                txt = QString::number(b.value, 'f', 1) + (showUnit ? row.unitSuffix : QString());
            }
            p.setPen(kAccentBlue);
            p.drawText(b.rect.adjusted(2, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft, txt);
            if (multiDim && bi + 1 < boxes.size()) {
                const int tw = p.fontMetrics().horizontalAdvance(txt);
                p.setPen(kTextMuted);
                p.drawText(b.rect.left() + 2 + tw, y + kTimelineRowHeight - 6, ",");
            }
        }

        // Temporal keyframes on property row (when Graph Editor is hidden)
        if (!graphVisible && rEdge > split) {
            for (std::size_t ki = 0; ki < prop->keyframes.size(); ++ki) {
                const auto& k = prop->keyframes[ki];
                TimeTicks kt = k.time;
                if (dragMode == DragMode::MoveKeyframe && dragLayerId == layer.id
                    && dragPropertyId == prop->id && dragKeyIndex == ki)
                    kt = dragPreviewKeyTime;
                const int kx = timeToX(kt);
                if (kx >= split && kx <= rEdge) {
                    const bool isSel = (propSelected && kt == curT)
                        || (dragMode == DragMode::MoveKeyframe && dragPropertyId == prop->id && dragKeyIndex == ki);
                    paintKeyframeDiamond(p, kx, y + kTimelineRowHeight / 2, k.in_interp, k.out_interp, isSel);
                }
            }
        }
    }

    void paintTimeline()
    {
        QPainter p(&view);
        p.fillRect(view.rect(), kBgPanel);
        if (!comp)
            return;

        const int split = trackStart();
        const int rEdge = rightEdge();

        // Track canvas background (work area vs outside work area + subtle vertical second gridlines)
        if (!graphVisible && rEdge > split) {
            p.fillRect(split, kHeaderTotal, rEdge - split, view.height() - kHeaderTotal, kBgTrackOutside);
            const TimeTicks waStartT = (dragMode == DragMode::WorkAreaStart || dragMode == DragMode::WorkAreaEnd)
                ? dragWorkAfterStart : comp->work_area_start;
            const TimeTicks waEndT = (dragMode == DragMode::WorkAreaStart || dragMode == DragMode::WorkAreaEnd)
                ? dragWorkAfterEnd : comp->work_area_end;
            const int waL = std::clamp(timeToX(waStartT), split, rEdge);
            const int waR = std::clamp(timeToX(waEndT), split, rEdge);
            p.fillRect(waL, kHeaderTotal, std::max(0, waR - waL), view.height() - kHeaderTotal, kBgTrackArea);

            // Subtle vertical major-second grid lines matching Time Ruler
            const TimeTicks span = std::max<TimeTicks>(1, viewEnd - viewStart);
            const double fps = std::max(1.0, comp->frame_rate.value());
            const double visibleSeconds = static_cast<double>(span) / static_cast<double>(kTicksPerSecond);
            const int pixelW = std::max(1, rEdge - split - 18);
            const double pxPerSec = static_cast<double>(pixelW) / std::max(0.01, visibleSeconds);
            const auto [majorFrames, minorFrames] = computeRulerSteps(pxPerSec, fps);
            (void)minorFrames;

            const std::int64_t startF = frame_from_ticks(viewStart, comp->frame_rate);
            const std::int64_t endF = frame_from_ticks(viewEnd, comp->frame_rate) + 1;
            const std::int64_t firstF = (startF / majorFrames) * majorFrames;
            p.setPen(QColor("#3f3f3f"));
            for (std::int64_t f = firstF; f <= endF; f += majorFrames) {
                const int gx = timeToX(ticks_from_frame(f, comp->frame_rate));
                if (gx > split && gx < rEdge)
                    p.drawLine(gx, kHeaderTotal, gx, view.height());
            }
        }

        // Paint only visible rows (virtualized for 2,000+ layers)
        const int firstRow = std::max(0, scroll.value() / kTimelineRowHeight);
        const int visibleCount = (view.height() - kHeaderTotal) / kTimelineRowHeight + 2;
        const int lastRow = std::min(static_cast<int>(rows.size()), firstRow + visibleCount);

        p.save();
        p.setClipRect(0, kHeaderTotal, rEdge, std::max(0, view.height() - kHeaderTotal));
        for (int i = firstRow; i < lastRow; ++i) {
            const int y = rowTopY(i);
            const auto& row = rows[static_cast<std::size_t>(i)];
            if (row.kind == DisplayRow::Kind::Layer)
                paintLayerRow(p, row, y);
            else if (row.kind == DisplayRow::Kind::Group)
                paintGroupRow(p, row, y);
            else
                paintPropertyRow(p, row, y);

            // Subtle horizontal row hairlines (slightly softer on track canvas)
            p.setPen(kBorderDivider);
            p.drawLine(0, y + kTimelineRowHeight - 1, split, y + kTimelineRowHeight - 1);
            if (!graphVisible && rEdge > split) {
                p.setPen(QColor("#303030"));
                p.drawLine(split + 1, y + kTimelineRowHeight - 1, rEdge, y + kTimelineRowHeight - 1);
            }
        }

        // Vertical column hairlines (ultra-subtle AE dividers)
        p.setPen(kBorderDivider);
        for (int c : {kColLock, kColName, kCol3D, kColMode, kColMatte, kColParent}) {
            const int dx = colRight(c);
            p.drawLine(dx, kHeaderTotal, dx, view.height());
        }

        // Reorder insertion indicator line
        if (dragMode == DragMode::ReorderLayer && dragReorderTarget >= 0) {
            const int targetDisplay = findRowForLayer(std::min(dragReorderTarget, static_cast<int>(comp->layers.size()) - 1));
            if (targetDisplay >= 0) {
                const int iy = rowTopY(targetDisplay) + (dragReorderTarget >= static_cast<int>(comp->layers.size()) ? kTimelineRowHeight : 0);
                p.setPen(QPen(kAccentBlue, 2));
                p.drawLine(0, iy, split, iy);
            }
        }

        // Pick-whip live drag line
        if (dragMode == DragMode::PickWhip) {
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(QPen(kAccentBlueBright, 1.5));
            p.drawLine(pickWhipOrigin, dragCursor);
            p.setRenderHint(QPainter::Antialiasing, false);
        }

        // CTI Playhead line across track area
        if (!graphVisible && rEdge > split) {
            const int ctiX = timeToX(session.playhead());
            if (ctiX >= split && ctiX <= rEdge) {
                p.setPen(QPen(kAccentBlue, 1));
                p.drawLine(ctiX, kHeaderTotal, ctiX, view.height());
            }
        }
        p.restore();

        // Header on top
        paintHeader(p);
    }

    void showBlendMenu(const LayerState& layer, const QPoint& globalPos)
    {
        auto* menu = new QMenu(&view);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        for (int i = 0; i < static_cast<int>(blendNames.size()); ++i) {
            auto* act = menu->addAction(QString::fromLatin1(blendNames[static_cast<std::size_t>(i)]));
            act->setCheckable(true);
            act->setChecked(static_cast<int>(layer.blend) == i);
            connect(act, &QAction::triggered, this, [this, before = layer, mode = static_cast<BlendMode>(i)] {
                auto after = before;
                after.blend = mode;
                commitLayerEdit(before, std::move(after));
            });
        }
        menu->popup(globalPos);
    }

    void showTrackMatteMenu(const LayerState& layer, const QPoint& globalPos)
    {
        auto* menu = new QMenu(&view);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        auto* noneAct = menu->addAction("No Track Matte");
        noneAct->setCheckable(true);
        noneAct->setChecked(layer.mode == TrackMatteMode::None);
        connect(noneAct, &QAction::triggered, this, [this, before = layer] {
            auto after = before;
            after.mode = TrackMatteMode::None;
            after.track_matte_layer_id = kInvalidEntityId;
            commitLayerEdit(before, std::move(after));
        });
        menu->addSeparator();
        for (int i = 0; i < static_cast<int>(comp->layers.size()); ++i) {
            const auto& cand = comp->layers[static_cast<std::size_t>(i)];
            if (cand.id == layer.id)
                continue;
            auto* sub = menu->addMenu(QString("%1. %2").arg(i + 1).arg(QString::fromStdString(cand.name)));
            for (int m = 1; m < static_cast<int>(matteNames.size()); ++m) {
                auto* act = sub->addAction(QString::fromLatin1(matteNames[static_cast<std::size_t>(m)]));
                act->setCheckable(true);
                act->setChecked(layer.track_matte_layer_id == cand.id && static_cast<int>(layer.mode) == m);
                connect(act, &QAction::triggered, this, [this, before = layer, targetId = cand.id, mode = static_cast<TrackMatteMode>(m)] {
                    auto after = before;
                    after.track_matte_layer_id = targetId;
                    after.mode = mode;
                    commitLayerEdit(before, std::move(after));
                });
            }
        }
        menu->popup(globalPos);
    }

    void showParentMenu(const LayerState& layer, const QPoint& globalPos)
    {
        auto* menu = new QMenu(&view);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        auto* noneAct = menu->addAction("None");
        noneAct->setCheckable(true);
        noneAct->setChecked(!is_valid_entity_id(layer.parent_id));
        connect(noneAct, &QAction::triggered, this, [this, before = layer] {
            auto after = before;
            after.parent_id = kInvalidEntityId;
            commitLayerEdit(before, std::move(after));
        });
        menu->addSeparator();
        for (int i = 0; i < static_cast<int>(comp->layers.size()); ++i) {
            const auto& cand = comp->layers[static_cast<std::size_t>(i)];
            if (cand.id == layer.id)
                continue;
            auto* act = menu->addAction(QString("%1. %2").arg(i + 1).arg(QString::fromStdString(cand.name)));
            act->setCheckable(true);
            act->setChecked(layer.parent_id == cand.id);
            connect(act, &QAction::triggered, this, [this, before = layer, pid = cand.id] {
                auto after = before;
                after.parent_id = pid;
                commitLayerEdit(before, std::move(after));
            });
        }
        menu->popup(globalPos);
    }

    void showLayerContextMenu(int layerIdx, const QPoint& globalPos)
    {
        if (!comp || layerIdx < 0 || layerIdx >= static_cast<int>(comp->layers.size()))
            return;
        const auto& layer = comp->layers[static_cast<std::size_t>(layerIdx)];
        QMenu menu(&view);
        connect(menu.addAction("Rename..."), &QAction::triggered, this, [this, before = layer] {
            bool ok = false;
            const QString name = QInputDialog::getText(&view, "Rename Layer", "Layer Name:",
                                                       QLineEdit::Normal, QString::fromStdString(before.name), &ok);
            if (ok && !name.trimmed().isEmpty()) {
                auto after = before;
                after.name = name.trimmed().toStdString();
                commitLayerEdit(before, std::move(after));
            }
        });
        connect(menu.addAction("Duplicate\tCtrl+D"), &QAction::triggered, &session, &StudioSession::duplicateLayer);
        connect(menu.addAction("Split Layer\tCtrl+Shift+D"), &QAction::triggered, &session, &StudioSession::splitLayer);
        connect(menu.addAction("Pre-compose...\tCtrl+Shift+C"), &QAction::triggered, &session, &StudioSession::precompose);
        menu.addSeparator();
        auto* soloAct = menu.addAction("Solo");
        soloAct->setCheckable(true);
        soloAct->setChecked(layer.solo);
        connect(soloAct, &QAction::triggered, this, [this, id = layer.id] { session.toggleLayerSolo(id); });
        auto* lockAct = menu.addAction("Lock");
        lockAct->setCheckable(true);
        lockAct->setChecked(layer.locked);
        connect(lockAct, &QAction::triggered, this, [this, id = layer.id] { session.toggleLayerLock(id); });
        menu.addSeparator();
        auto* newMenu = menu.addMenu("New");
        connect(newMenu->addAction("Solid..."), &QAction::triggered, this, [this] { session.addLayer(LayerKind::Solid); });
        connect(newMenu->addAction("Null Object"), &QAction::triggered, this, [this] { session.addLayer(LayerKind::Null); });
        connect(newMenu->addAction("Adjustment Layer"), &QAction::triggered, this, [this] { session.addLayer(LayerKind::Adjustment); });
        connect(newMenu->addAction("Shape Layer"), &QAction::triggered, this, [this] { session.addLayer(LayerKind::Shape); });
        connect(newMenu->addAction("Text"), &QAction::triggered, this, [this] { session.addLayer(LayerKind::Text); });
        menu.addSeparator();
        connect(menu.addAction("Delete Layer"), &QAction::triggered, &session, &StudioSession::deleteSelectedLayers);
        menu.exec(globalPos);
    }

    void showKeyframeContextMenu(int layerIdx, EntityId propId, std::size_t keyIdx, const QPoint& globalPos)
    {
        if (!comp || layerIdx < 0 || layerIdx >= static_cast<int>(comp->layers.size()))
            return;
        const auto& before = comp->layers[static_cast<std::size_t>(layerIdx)];
        QMenu menu(&view);
        const auto setInterp = [this, before, propId, keyIdx](InterpMode inM, InterpMode outM, double inInf, double outInf) {
            auto after = before;
            auto* prop = findMutableProperty(after, propId);
            if (!prop || keyIdx >= prop->keyframes.size())
                return;
            auto& kf = prop->keyframes[keyIdx];
            kf.in_interp = inM;
            kf.out_interp = outM;
            kf.in_tangent = Tangent{inInf, 0.0};
            kf.out_tangent = Tangent{outInf, 0.0};
            commitLayerEdit(before, std::move(after));
        };
        connect(menu.addAction("Easy Ease\tF9"), &QAction::triggered, this,
                [setInterp] { setInterp(InterpMode::Bezier, InterpMode::Bezier, 0.3333333333, 0.3333333333); });
        connect(menu.addAction("Easy Ease In\tShift+F9"), &QAction::triggered, this,
                [setInterp] { setInterp(InterpMode::Bezier, InterpMode::Linear, 0.3333333333, 0.0); });
        connect(menu.addAction("Easy Ease Out\tCtrl+Shift+F9"), &QAction::triggered, this,
                [setInterp] { setInterp(InterpMode::Linear, InterpMode::Bezier, 0.0, 0.3333333333); });
        menu.addSeparator();
        connect(menu.addAction("Linear"), &QAction::triggered, this,
                [setInterp] { setInterp(InterpMode::Linear, InterpMode::Linear, 0.0, 0.0); });
        connect(menu.addAction("Toggle Hold Keyframe"), &QAction::triggered, this,
                [setInterp] { setInterp(InterpMode::Linear, InterpMode::Hold, 0.0, 0.0); });
        connect(menu.addAction("Auto Bezier"), &QAction::triggered, this,
                [setInterp] { setInterp(InterpMode::Bezier, InterpMode::Bezier, 0.3333333333, 0.3333333333); });
        menu.addSeparator();
        connect(menu.addAction("Delete Keyframe"), &QAction::triggered, this, [this, before, propId, keyIdx] {
            auto after = before;
            auto* prop = findMutableProperty(after, propId);
            if (!prop || keyIdx >= prop->keyframes.size())
                return;
            if (prop->keyframes.size() == 1)
                prop->base_value = prop->keyframes.front().value;
            prop->keyframes.erase(prop->keyframes.begin() + static_cast<std::ptrdiff_t>(keyIdx));
            commitLayerEdit(before, std::move(after));
        });
        menu.exec(globalPos);
    }

    bool handleMousePress(QMouseEvent* event)
    {
        if (!comp)
            return false;
        const QPoint pos = event->position().toPoint();
        const int split = trackStart();
        const int rEdge = rightEdge();

        // Row 2: Top bar interactions (y = 0..36)
        if (pos.y() < kTopBarHeight) {
            if (shyMasterRect.contains(pos)) {
                shyMaster = !shyMaster;
                rebuildRows();
                view.update();
                return true;
            }
            if (frameBlendMasterRect.contains(pos)) {
                frameBlendMaster = !frameBlendMaster;
                view.update();
                return true;
            }
            if (motionBlurMasterRect.contains(pos)) {
                motionBlurMaster = !motionBlurMaster;
                view.update();
                return true;
            }
            if (pos.x() < 114) {
                dragMode = DragMode::ScrubTimecode;
                dragStartX = pos.x();
                dragStartTime = session.playhead();
                return true;
            }
            if (pos.x() >= split && pos.x() <= rEdge) {
                dragMode = DragMode::ScrubRuler;
                session.seek(xToTime(pos.x(), session.snapping()));
                return true;
            }
            return true;
        }

        // Row 3: Column header (Left) & AE Work Area Bar (Right) (y = 36..56)
        if (pos.y() < kHeaderTotal) {
            if (pos.x() >= split && pos.x() <= rEdge && event->button() == Qt::LeftButton) {
                const int waL = timeToX(comp->work_area_start);
                const int waR = timeToX(comp->work_area_end);
                if (std::abs(pos.x() - waL) <= 8) {
                    dragMode = DragMode::WorkAreaStart;
                    dragWorkBeforeStart = comp->work_area_start;
                    dragWorkBeforeEnd = comp->work_area_end;
                    dragWorkAfterStart = comp->work_area_start;
                    dragWorkAfterEnd = comp->work_area_end;
                    return true;
                }
                if (std::abs(pos.x() - waR) <= 8) {
                    dragMode = DragMode::WorkAreaEnd;
                    dragWorkBeforeStart = comp->work_area_start;
                    dragWorkBeforeEnd = comp->work_area_end;
                    dragWorkAfterStart = comp->work_area_start;
                    dragWorkAfterEnd = comp->work_area_end;
                    return true;
                }
                return true;
            }
            const int div = dividerAt(pos.x());
            if (div >= 0 && event->button() == Qt::LeftButton) {
                dragMode = DragMode::ResizeColumn;
                dragColumn = div;
                dragStartX = pos.x();
                dragStartColWidth = widths[static_cast<std::size_t>(div)];
                return true;
            }
            return true;
        }

        // Row body interactions
        const int rIdx = rowAtY(pos.y());
        if (rIdx < 0)
            return true;
        const auto& row = rows[static_cast<std::size_t>(rIdx)];
        const int rowY = rowTopY(rIdx);

        // Right-click context menus
        if (event->button() == Qt::RightButton) {
            if (row.kind == DisplayRow::Kind::Property && !graphVisible && pos.x() >= split) {
                const auto& layer = comp->layers[static_cast<std::size_t>(row.layerIndex)];
                if (const auto* prop = findConstProperty(layer, row.propertyId)) {
                    for (std::size_t ki = 0; ki < prop->keyframes.size(); ++ki) {
                        if (std::abs(timeToX(prop->keyframes[ki].time) - pos.x()) <= 7) {
                            showKeyframeContextMenu(row.layerIndex, row.propertyId, ki, event->globalPosition().toPoint());
                            return true;
                        }
                    }
                }
            }
            session.selectLayer(row.layerId);
            showLayerContextMenu(row.layerIndex, event->globalPosition().toPoint());
            return true;
        }

        if (event->button() != Qt::LeftButton)
            return false;

        // Group row toggle
        if (row.kind == DisplayRow::Kind::Group) {
            if (collapsedGroups.contains(row.groupKey))
                collapsedGroups.remove(row.groupKey);
            else
                collapsedGroups.insert(row.groupKey);
            rebuildRows();
            view.update();
            return true;
        }

        // Property row interactions
        if (row.kind == DisplayRow::Kind::Property) {
            session.selectProperty(row.layerId, row.propertyId);
            if (pos.x() < split) {
                const int col = colAt(pos.x());
                if (col == kColEye) {
                    jumpPropertyKeyframe(row.layerIndex, row.propertyId, false);
                    return true;
                }
                if (col == kColAudio) {
                    toggleKeyframeAtPlayhead(row.layerIndex, row.propertyId);
                    return true;
                }
                if (col == kColSolo) {
                    jumpPropertyKeyframe(row.layerIndex, row.propertyId, true);
                    return true;
                }
                const int stopX = colLeft(kColName) + 14 * row.indent + 8;
                if (pos.x() >= stopX - 2 && pos.x() <= stopX + 16) {
                    toggleStopwatch(row.layerIndex, row.propertyId);
                    return true;
                }
                // Check inline scrubbable numeric value hit boxes
                for (const auto& box : propertyValueBoxes(row, rowY)) {
                    if (box.rect.contains(pos)) {
                        dragMode = DragMode::ScrubValue;
                        dragLayerIndex = row.layerIndex;
                        dragLayerId = row.layerId;
                        dragPropertyId = row.propertyId;
                        dragValueComponent = box.component;
                        dragStartX = pos.x();
                        dragValueOrigin = box.value;
                        dragValueStep = row.scrubStep;
                        dragValueMin = row.minVal;
                        dragValueMax = row.maxVal;
                        dragMergeId = next_entity_id();
                        return true;
                    }
                }
                return true;
            }
            // Right track area on property row: hit-test keyframe diamonds
            if (!graphVisible && pos.x() >= split) {
                const auto& layer = comp->layers[static_cast<std::size_t>(row.layerIndex)];
                if (const auto* prop = findConstProperty(layer, row.propertyId)) {
                    for (std::size_t ki = 0; ki < prop->keyframes.size(); ++ki) {
                        if (std::abs(timeToX(prop->keyframes[ki].time) - pos.x()) <= 7) {
                            session.seekExact(prop->keyframes[ki].time);
                            dragMode = DragMode::MoveKeyframe;
                            dragLayerIndex = row.layerIndex;
                            dragLayerId = row.layerId;
                            dragPropertyId = row.propertyId;
                            dragKeyIndex = ki;
                            dragPreviewKeyTime = prop->keyframes[ki].time;
                            return true;
                        }
                    }
                }
                session.seek(xToTime(pos.x(), session.snapping()));
                return true;
            }
            return true;
        }

        // Layer row interactions
        const auto& layer = comp->layers[static_cast<std::size_t>(row.layerIndex)];

        // Left columns
        if (pos.x() < split) {
            const int col = colAt(pos.x());
            if (col == kColName) {
                // Expand chevron hit test
                if (pos.x() <= colLeft(kColName) + 15) {
                    view.toggleLayerExpanded(row.layerIndex);
                    return true;
                }
                // Multi-selection modifiers
                if (event->modifiers() & (Qt::ControlModifier | Qt::MetaModifier)) {
                    session.toggleLayerSelection(layer.id);
                    return true;
                }
                if (event->modifiers() & Qt::ShiftModifier) {
                    const auto curIt = std::ranges::find(comp->layers, session.selectedLayer(), &LayerState::id);
                    if (curIt != comp->layers.end()) {
                        const int a = static_cast<int>(std::distance(comp->layers.begin(), curIt));
                        const int b = row.layerIndex;
                        std::vector<EntityId> ids;
                        for (int k = std::min(a, b); k <= std::max(a, b); ++k)
                            ids.push_back(comp->layers[static_cast<std::size_t>(k)].id);
                        session.selectLayers(std::move(ids), layer.id);
                        return true;
                    }
                }
                session.selectLayer(layer.id);
                // Begin potential layer reorder drag
                dragMode = DragMode::ReorderLayer;
                dragLayerIndex = row.layerIndex;
                dragLayerId = layer.id;
                dragStartY = pos.y();
                dragReorderTarget = -1;
                return true;
            }

            session.selectLayer(layer.id);

            // Switch toggles
            if (col == kColEye || (col >= kColShy && col <= kCol3D)) {
                auto after = layer;
                if (col == kColEye) after.enabled = !after.enabled;
                else if (col == kColShy) after.shy = !after.shy;
                else if (col == kColCollapse) after.collapse_transformations = !after.collapse_transformations;
                else if (col == kColQuality) after.quality = (after.quality == LayerQuality::Best) ? LayerQuality::Draft : LayerQuality::Best;
                else if (col == kColFx) after.effects_enabled = !after.effects_enabled;
                else if (col == kColFrameBlend) after.frame_blend = !after.frame_blend;
                else if (col == kColMotionBlur) after.motion_blur = !after.motion_blur;
                else if (col == kColAdj) after.kind = (after.kind == LayerKind::Adjustment) ? LayerKind::Solid : LayerKind::Adjustment;
                else if (col == kCol3D) after.three_d = !after.three_d;
                commitLayerEdit(layer, std::move(after));
                return true;
            }
            if (col == kColSolo) {
                session.toggleLayerSolo(layer.id);
                return true;
            }
            if (col == kColLock) {
                session.toggleLayerLock(layer.id);
                return true;
            }
            if (col == kColMode) {
                showBlendMenu(layer, event->globalPosition().toPoint());
                return true;
            }
            if (col == kColMatte) {
                showTrackMatteMenu(layer, event->globalPosition().toPoint());
                return true;
            }
            if (col == kColParent) {
                if (pos.x() < colLeft(kColParent) + 18) {
                    dragMode = DragMode::PickWhip;
                    dragLayerIndex = row.layerIndex;
                    dragLayerId = layer.id;
                    pickWhipOrigin = pos;
                    dragCursor = pos;
                    return true;
                }
                showParentMenu(layer, event->globalPosition().toPoint());
                return true;
            }
            return true;
        }

        // Right track area on Layer row (when Graph Editor is hidden)
        if (!graphVisible && pos.x() >= split) {
            session.selectLayer(layer.id);

            // Layer edge trim handles take priority on unlocked layers
            const int x1 = timeToX(layer.in_point);
            const int x2 = timeToX(layer.out_point);
            if (!layer.locked) {
                if (std::abs(pos.x() - x2) <= 6) {
                    dragMode = DragMode::TrimOut;
                    dragLayerIndex = row.layerIndex;
                    dragLayerId = layer.id;
                    dragPreviewIn = layer.in_point;
                    dragPreviewOut = layer.out_point;
                    return true;
                }
                if (std::abs(pos.x() - x1) <= 6) {
                    dragMode = DragMode::TrimIn;
                    dragLayerIndex = row.layerIndex;
                    dragLayerId = layer.id;
                    dragPreviewIn = layer.in_point;
                    dragPreviewOut = layer.out_point;
                    return true;
                }
            }

            // Summary keyframe diamonds inside the bar seek to that keyframe
            if (row.layerIndex < static_cast<int>(layerKeys.size())) {
                for (const TimeTicks kt : layerKeys[static_cast<std::size_t>(row.layerIndex)]) {
                    if (std::abs(timeToX(kt) - pos.x()) <= 6) {
                        session.seekExact(kt);
                        return true;
                    }
                }
            }

            if (!layer.locked && pos.x() > x1 + 6 && pos.x() < x2 - 6) {
                dragMode = DragMode::SlipLayer;
                dragLayerIndex = row.layerIndex;
                dragLayerId = layer.id;
                dragStartTime = xToTime(pos.x(), false);
                dragOrigIn = layer.in_point;
                dragOrigOut = layer.out_point;
                dragPreviewIn = layer.in_point;
                dragPreviewOut = layer.out_point;
                return true;
            }
            session.seek(xToTime(pos.x(), session.snapping()));
            return true;
        }
        return false;
    }

    bool handleMouseDoubleClick(QMouseEvent* event)
    {
        if (!comp || event->button() != Qt::LeftButton)
            return false;
        const QPoint pos = event->position().toPoint();
        const int rIdx = rowAtY(pos.y());
        if (rIdx < 0)
            return false;
        const auto& row = rows[static_cast<std::size_t>(rIdx)];
        if (row.kind == DisplayRow::Kind::Property && pos.x() < trackStart()) {
            const int rowY = rowTopY(rIdx);
            for (const auto& box : propertyValueBoxes(row, rowY)) {
                if (box.rect.contains(pos)) {
                    bool ok = false;
                    const double val = QInputDialog::getDouble(
                        &view, row.label, QString("Enter value for %1:").arg(row.label),
                        box.value, row.minVal, row.maxVal, 2, &ok);
                    if (ok)
                        setPropertyComponentValue(row.layerIndex, row.propertyId, box.component, val, kInvalidEntityId);
                    return true;
                }
            }
        }
        if (row.kind == DisplayRow::Kind::Layer && colAt(pos.x()) == kColName) {
            const auto& layer = comp->layers[static_cast<std::size_t>(row.layerIndex)];
            if (layer.kind == LayerKind::Precomp && is_valid_entity_id(layer.source_id)) {
                session.openComposition(layer.source_id);
                return true;
            }
            view.toggleLayerExpanded(row.layerIndex);
            return true;
        }
        return false;
    }

    bool handleMouseMove(QMouseEvent* event)
    {
        if (!comp)
            return false;
        const QPoint pos = event->position().toPoint();
        dragCursor = pos;

        if (dragMode == DragMode::None) {
            const int split = trackStart();
            // Update hover cursor on column dividers and Work Area bracket tabs
            if (pos.y() >= kTopBarHeight && pos.y() < kHeaderTotal) {
                if (pos.x() < split && dividerAt(pos.x()) >= 0) {
                    view.setCursor(Qt::SplitHCursor);
                    return true;
                }
                if (pos.x() >= split) {
                    const int waL = timeToX(comp->work_area_start);
                    const int waR = timeToX(comp->work_area_end);
                    if (std::abs(pos.x() - waL) <= 8 || std::abs(pos.x() - waR) <= 8) {
                        view.setCursor(Qt::SizeHorCursor);
                        return true;
                    }
                }
            }
            const int rIdx = rowAtY(pos.y());
            if (rIdx >= 0) {
                const auto& row = rows[static_cast<std::size_t>(rIdx)];
                if (row.kind == DisplayRow::Kind::Property && pos.x() < split) {
                    for (const auto& box : propertyValueBoxes(row, rowTopY(rIdx))) {
                        if (box.rect.contains(pos)) {
                            view.setCursor(Qt::SizeHorCursor);
                            return true;
                        }
                    }
                } else if (row.kind == DisplayRow::Kind::Layer && !graphVisible && pos.x() >= split) {
                    const auto& layer = comp->layers[static_cast<std::size_t>(row.layerIndex)];
                    if (std::abs(pos.x() - timeToX(layer.in_point)) <= 6
                        || std::abs(pos.x() - timeToX(layer.out_point)) <= 6) {
                        view.setCursor(Qt::SizeHorCursor);
                        return true;
                    }
                }
            }
            view.unsetCursor();
            return false;
        }

        if (dragMode == DragMode::ScrubRuler) {
            session.seek(xToTime(pos.x(), session.snapping()));
            return true;
        }
        if (dragMode == DragMode::ScrubTimecode) {
            const int dx = pos.x() - dragStartX;
            const TimeTicks delta = ticks_from_frame(dx / 2, comp->frame_rate);
            session.seek(std::clamp<TimeTicks>(dragStartTime + delta, 0, comp->duration));
            return true;
        }
        if (dragMode == DragMode::ResizeColumn) {
            const int delta = pos.x() - dragStartX;
            const int next = std::clamp(dragStartColWidth + delta,
                                        kMinWidths[static_cast<std::size_t>(dragColumn)], 360);
            widths[static_cast<std::size_t>(dragColumn)] = next;
            layoutChildWidgets();
            view.update();
            return true;
        }
        if (dragMode == DragMode::TrimIn) {
            const TimeTicks t = xToTime(pos.x(), session.snapping());
            const TimeTicks minLen = ticks_from_frame(1, comp->frame_rate);
            dragPreviewIn = std::clamp<TimeTicks>(t, 0, std::max<TimeTicks>(0, dragPreviewOut - minLen));
            view.update();
            return true;
        }
        if (dragMode == DragMode::TrimOut) {
            const TimeTicks t = xToTime(pos.x(), session.snapping());
            const TimeTicks minLen = ticks_from_frame(1, comp->frame_rate);
            dragPreviewOut = std::clamp<TimeTicks>(t, dragPreviewIn + minLen, comp->duration);
            view.update();
            return true;
        }
        if (dragMode == DragMode::SlipLayer) {
            const TimeTicks nowT = xToTime(pos.x(), false);
            TimeTicks delta = nowT - dragStartTime;
            if (session.snapping()) {
                const auto frames = frame_from_ticks(delta, comp->frame_rate);
                delta = ticks_from_frame(frames, comp->frame_rate);
            }
            const TimeTicks dur = dragOrigOut - dragOrigIn;
            TimeTicks nIn = std::clamp<TimeTicks>(dragOrigIn + delta, 0, std::max<TimeTicks>(0, comp->duration - dur));
            dragPreviewIn = nIn;
            dragPreviewOut = nIn + dur;
            view.update();
            return true;
        }
        if (dragMode == DragMode::ScrubValue) {
            const double mult = (event->modifiers() & Qt::ShiftModifier) ? 10.0
                : ((event->modifiers() & (Qt::ControlModifier | Qt::MetaModifier)) ? 0.1 : 1.0);
            const double nextVal = std::clamp(dragValueOrigin + static_cast<double>(pos.x() - dragStartX) * dragValueStep * mult,
                                              dragValueMin, dragValueMax);
            setPropertyComponentValue(dragLayerIndex, dragPropertyId, dragValueComponent, nextVal, dragMergeId);
            return true;
        }
        if (dragMode == DragMode::MoveKeyframe) {
            dragPreviewKeyTime = xToTime(pos.x(), session.snapping());
            view.update();
            return true;
        }
        if (dragMode == DragMode::WorkAreaStart) {
            const TimeTicks t = xToTime(pos.x(), session.snapping());
            const TimeTicks minLen = ticks_from_frame(1, comp->frame_rate);
            dragWorkAfterStart = std::clamp<TimeTicks>(t, 0, std::max<TimeTicks>(0, dragWorkBeforeEnd - minLen));
            dragWorkAfterEnd = dragWorkBeforeEnd;
            dragWorkDirty = true;
            view.update();
            return true;
        }
        if (dragMode == DragMode::WorkAreaEnd) {
            const TimeTicks t = xToTime(pos.x(), session.snapping());
            const TimeTicks minLen = ticks_from_frame(1, comp->frame_rate);
            dragWorkAfterStart = dragWorkBeforeStart;
            dragWorkAfterEnd = std::clamp<TimeTicks>(t, dragWorkBeforeStart + minLen, comp->duration);
            dragWorkDirty = true;
            view.update();
            return true;
        }
        if (dragMode == DragMode::ReorderLayer) {
            if (std::abs(pos.y() - dragStartY) > 6) {
                const int rIdx = rowAtY(pos.y());
                if (rIdx >= 0)
                    dragReorderTarget = rows[static_cast<std::size_t>(rIdx)].layerIndex;
            }
            view.update();
            return true;
        }
        if (dragMode == DragMode::PickWhip) {
            view.update();
            return true;
        }
        return false;
    }

    bool handleMouseRelease(QMouseEvent* event)
    {
        if (dragMode == DragMode::None || !comp)
            return false;
        const DragMode finished = dragMode;
        dragMode = DragMode::None;

        if (finished == DragMode::ResizeColumn) {
            QVariantList list;
            for (int w : widths)
                list.push_back(w);
            QSettings().setValue(kColumnsSettingsKey, list);
        } else if (finished == DragMode::TrimIn || finished == DragMode::TrimOut || finished == DragMode::SlipLayer) {
            if (dragLayerIndex >= 0 && dragLayerIndex < static_cast<int>(comp->layers.size())) {
                const auto& before = comp->layers[static_cast<std::size_t>(dragLayerIndex)];
                auto after = before;
                if (finished == DragMode::TrimIn)
                    after.in_point = dragPreviewIn;
                else if (finished == DragMode::TrimOut)
                    after.out_point = dragPreviewOut;
                else {
                    const TimeTicks delta = dragPreviewIn - before.in_point;
                    after.in_point = dragPreviewIn;
                    after.out_point = dragPreviewOut;
                    after.start_time += delta;
                }
                if (after != before) {
                    commitLayerEdit(before, std::move(after));
                } else if (dragLayerIndex < static_cast<int>(layerKeys.size())) {
                    // Click without drag on a keyframe sitting at an edge seeks to that keyframe
                    const int px = event->position().toPoint().x();
                    for (const TimeTicks kt : layerKeys[static_cast<std::size_t>(dragLayerIndex)]) {
                        if (std::abs(timeToX(kt) - px) <= 6) {
                            session.seekExact(kt);
                            break;
                        }
                    }
                }
            }
        } else if (finished == DragMode::MoveKeyframe) {
            if (dragLayerIndex >= 0 && dragLayerIndex < static_cast<int>(comp->layers.size())) {
                const auto& before = comp->layers[static_cast<std::size_t>(dragLayerIndex)];
                auto after = before;
                if (auto* prop = findMutableProperty(after, dragPropertyId)) {
                    if (dragKeyIndex < prop->keyframes.size()) {
                        prop->keyframes[dragKeyIndex].time = dragPreviewKeyTime;
                        std::ranges::sort(prop->keyframes, {}, &Keyframe::time);
                        commitLayerEdit(before, std::move(after));
                    }
                }
            }
        } else if ((finished == DragMode::WorkAreaStart || finished == DragMode::WorkAreaEnd) && dragWorkDirty) {
            dragWorkDirty = false;
            session.execute(std::make_unique<WorkAreaEdit>(
                comp->id, dragWorkBeforeStart, dragWorkBeforeEnd, dragWorkAfterStart, dragWorkAfterEnd));
        } else if (finished == DragMode::ReorderLayer && dragReorderTarget >= 0 && dragReorderTarget != dragLayerIndex) {
            session.reorderLayer(dragLayerIndex, dragReorderTarget);
            dragReorderTarget = -1;
        } else if (finished == DragMode::PickWhip) {
            const int rIdx = rowAtY(event->position().toPoint().y());
            if (rIdx >= 0 && dragLayerIndex >= 0 && dragLayerIndex < static_cast<int>(comp->layers.size())) {
                const auto targetId = rows[static_cast<std::size_t>(rIdx)].layerId;
                const auto& before = comp->layers[static_cast<std::size_t>(dragLayerIndex)];
                if (targetId != before.id) {
                    auto after = before;
                    after.parent_id = targetId;
                    commitLayerEdit(before, std::move(after));
                }
            }
        }

        view.update();
        return true;
    }

    bool handleWheel(QWheelEvent* event)
    {
        if (!comp)
            return false;
        const QPoint pos = event->position().toPoint();
        const int split = trackStart();
        if (pos.x() >= split && (event->modifiers() & (Qt::AltModifier | Qt::ControlModifier | Qt::MetaModifier))) {
            const double factor = event->angleDelta().y() > 0 ? 0.8 : 1.25;
            const double frac = static_cast<double>(pos.x() - split) / std::max(1.0, static_cast<double>(rightEdge() - split));
            zoomTimeline(factor, frac);
            return true;
        }
        const int delta = event->angleDelta().y();
        if (delta != 0) {
            scroll.setValue(scroll.value() - (delta > 0 ? kTimelineRowHeight * 2 : -kTimelineRowHeight * 2));
            return true;
        }
        return false;
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched != &view)
            return false;
        switch (event->type()) {
        case QEvent::Paint:
            paintTimeline();
            return true;
        case QEvent::Resize:
            layoutChildWidgets();
            return false;
        case QEvent::MouseButtonPress:
            return handleMousePress(static_cast<QMouseEvent*>(event));
        case QEvent::MouseButtonDblClick:
            return handleMouseDoubleClick(static_cast<QMouseEvent*>(event));
        case QEvent::MouseMove:
            return handleMouseMove(static_cast<QMouseEvent*>(event));
        case QEvent::MouseButtonRelease:
            return handleMouseRelease(static_cast<QMouseEvent*>(event));
        case QEvent::Wheel:
            return handleWheel(static_cast<QWheelEvent*>(event));
        case QEvent::ToolTip: {
            const auto* help = static_cast<QHelpEvent*>(event);
            const QPoint pos = help->pos();
            if (pos.y() < kTopBarHeight) {
                if (shyMasterRect.contains(pos)) {
                    QToolTip::showText(help->globalPos(), "Hides all layers for which the Shy switch is set", &view);
                    return true;
                }
                if (frameBlendMasterRect.contains(pos)) {
                    QToolTip::showText(help->globalPos(), "Enables Frame Blending for all layers with the Frame Blending switch set", &view);
                    return true;
                }
                if (motionBlurMasterRect.contains(pos)) {
                    QToolTip::showText(help->globalPos(), "Enables Motion Blur for all layers with the Motion Blur switch set", &view);
                    return true;
                }
            }
            if (pos.y() >= kTopBarHeight && pos.y() < kHeaderTotal) {
                if (pos.x() >= trackStart()) {
                    QToolTip::showText(help->globalPos(), "Work Area \u2014 Drag blue bracket tabs to set preview/render range", &view);
                    return true;
                }
                static constexpr std::array<const char*, kColCount> tips{
                    "Video (Visibility)", "Audio", "Solo", "Lock", "Layer Name",
                    "Shy", "Collapse Transformations", "Quality (Best / Draft)",
                    "Effects", "Frame Blending", "Motion Blur", "Adjustment Layer",
                    "3D Layer", "Blend Mode", "Track Matte", "Parent & Link (Drag Pick-Whip)"};
                const int c = colAt(pos.x());
                if (c >= 0 && c < kColCount) {
                    QToolTip::showText(help->globalPos(), QString::fromLatin1(tips[static_cast<std::size_t>(c)]), &view);
                    return true;
                }
            }
            return false;
        }
        default:
            return false;
        }
    }

    enum class DragMode {
        None,
        ScrubRuler,
        ScrubTimecode,
        ResizeColumn,
        TrimIn,
        TrimOut,
        SlipLayer,
        ScrubValue,
        MoveKeyframe,
        WorkAreaStart,
        WorkAreaEnd,
        ReorderLayer,
        PickWhip
    };

    TimelineWidget& view;
    StudioSession& session;
    SceneSnapshotPtr comp;
    QScrollBar scroll;
    QLabel details;
    QWidget* graphWidget{nullptr};
    bool graphVisible{false};
    bool shyMaster{false};
    bool frameBlendMaster{false};
    bool motionBlurMaster{true};
    QString searchFilter;

    std::array<int, kColCount> widths = kDefaultWidths;
    std::vector<DisplayRow> rows;
    std::vector<std::vector<TimeTicks>> layerKeys;
    std::unordered_set<EntityId> expandedLayers;
    QSet<QString> collapsedGroups;

    TimeTicks viewStart{0};
    TimeTicks viewEnd{1};

    QRect shyMasterRect;
    QRect frameBlendMasterRect;
    QRect motionBlurMasterRect;

    DragMode dragMode{DragMode::None};
    int dragColumn{-1};
    int dragStartX{0};
    int dragStartY{0};
    int dragStartColWidth{0};
    int dragLayerIndex{-1};
    EntityId dragLayerId{kInvalidEntityId};
    EntityId dragPropertyId{kInvalidEntityId};
    std::size_t dragKeyIndex{0};
    int dragValueComponent{0};
    double dragValueOrigin{0.0};
    double dragValueStep{1.0};
    double dragValueMin{-1.0e7};
    double dragValueMax{1.0e7};
    EntityId dragMergeId{kInvalidEntityId};
    TimeTicks dragStartTime{0};
    TimeTicks dragOrigIn{0};
    TimeTicks dragOrigOut{0};
    TimeTicks dragPreviewIn{0};
    TimeTicks dragPreviewOut{0};
    TimeTicks dragPreviewKeyTime{0};
    TimeTicks dragWorkBeforeStart{0};
    TimeTicks dragWorkBeforeEnd{0};
    TimeTicks dragWorkAfterStart{0};
    TimeTicks dragWorkAfterEnd{0};
    bool dragWorkDirty{false};
    int dragReorderTarget{-1};
    QPoint pickWhipOrigin;
    QPoint dragCursor;

    QFont uiMicro;
    QFont uiSmall;
    QFont uiRegular;
    QFont uiBold;
    QFont mono;
    QFont timecodeFont;
};

TimelineWidget::TimelineWidget(StudioSession& session, QWidget* parent)
    : QWidget(parent), impl_(std::make_unique<Impl>(*this, session))
{}

TimelineWidget::~TimelineWidget() = default;

void TimelineWidget::resetColumns()
{
    QSettings().remove(kColumnsSettingsKey);
    impl_->widths = kDefaultWidths;
    impl_->layoutChildWidgets();
    update();
}

void TimelineWidget::setSearchFilter(const QString& text)
{
    if (impl_->searchFilter == text)
        return;
    impl_->searchFilter = text;
    impl_->rebuildRows();
    update();
}

void TimelineWidget::setGraphWidget(QWidget* graphWidget)
{
    impl_->graphWidget = graphWidget;
    if (graphWidget) {
        graphWidget->setParent(this);
        if (auto* g = qobject_cast<GraphEditorWidget*>(graphWidget)) {
            g->setEmbeddedMode(true);
            g->setExternalTimeRange(impl_->viewStart, impl_->viewEnd);
            QObject::connect(g, &GraphEditorWidget::timeRangeRequested, this,
                             [this](TimeTicks start, TimeTicks end) { setViewRange(start, end); });
        }
    }
    impl_->layoutChildWidgets();
}

void TimelineWidget::setGraphVisible(bool visible)
{
    if (impl_->graphVisible == visible)
        return;
    impl_->graphVisible = visible;
    impl_->layoutChildWidgets();
    emit graphVisibleChanged(visible);
    update();
}

bool TimelineWidget::isGraphVisible() const
{
    return impl_->graphVisible;
}

void TimelineWidget::setViewRange(TimeTicks start, TimeTicks end)
{
    impl_->setViewRange(start, end);
}

std::pair<TimeTicks, TimeTicks> TimelineWidget::viewRange() const
{
    return {impl_->viewStart, impl_->viewEnd};
}

void TimelineWidget::zoomTimeline(double factor, double anchorFraction)
{
    impl_->zoomTimeline(factor, anchorFraction);
}

QRect TimelineWidget::layerCellRect(int layerIndex, int columnIndex) const
{
    const int rIdx = impl_->findRowForLayer(layerIndex);
    if (rIdx < 0 || columnIndex < 0 || columnIndex >= kColCount)
        return {};
    return QRect(impl_->colLeft(columnIndex), impl_->rowTopY(rIdx),
                 impl_->widths[static_cast<std::size_t>(columnIndex)], kTimelineRowHeight);
}

QRect TimelineWidget::trackAreaRect() const
{
    const int s = impl_->trackStart();
    const int r = impl_->rightEdge();
    return QRect(s, kHeaderTotal, std::max(0, r - s), std::max(0, height() - kHeaderTotal));
}

QRect TimelineWidget::rulerAreaRect() const
{
    const int s = impl_->trackStart();
    const int r = impl_->rightEdge();
    return QRect(s, kTimeNavHeight, std::max(0, r - s), kTopBarHeight - kTimeNavHeight);
}

int TimelineWidget::timeToX(TimeTicks time) const
{
    return impl_->timeToX(time);
}

int TimelineWidget::columnDividerX(int columnIndex) const
{
    if (columnIndex < 0 || columnIndex >= kColCount)
        return 0;
    return impl_->colRight(columnIndex);
}

int TimelineWidget::layerCount() const
{
    return impl_->comp ? static_cast<int>(impl_->comp->layers.size()) : 0;
}

int TimelineWidget::displayedRowCount() const
{
    return static_cast<int>(impl_->rows.size());
}

void TimelineWidget::toggleLayerExpanded(int layerIndex)
{
    if (!impl_->comp || layerIndex < 0 || layerIndex >= static_cast<int>(impl_->comp->layers.size()))
        return;
    const EntityId id = impl_->comp->layers[static_cast<std::size_t>(layerIndex)].id;
    if (impl_->expandedLayers.contains(id))
        impl_->expandedLayers.erase(id);
    else
        impl_->expandedLayers.insert(id);
    impl_->rebuildRows();
    update();
}

bool TimelineWidget::isLayerExpanded(int layerIndex) const
{
    if (!impl_->comp || layerIndex < 0 || layerIndex >= static_cast<int>(impl_->comp->layers.size()))
        return false;
    return impl_->expandedLayers.contains(impl_->comp->layers[static_cast<std::size_t>(layerIndex)].id);
}

QWidget* makeTimeline(StudioSession& session)
{
    return new TimelineWidget(session);
}
