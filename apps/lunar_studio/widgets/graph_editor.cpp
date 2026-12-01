#include "graph_editor.hpp"

#include "scrubbable_number_edit.hpp"
#include "../ui/icons.hpp"
#include "../ui/tokens.hpp"
#include "../workspace/session.hpp"
#include "lunar/core/graph_curve.hpp"

#include <QAction>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <set>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using namespace lunar;
using namespace lunar::ui;

constexpr BezierTiming easyEase{1.0 / 3.0, 0.0, 2.0 / 3.0, 1.0};

template <typename Layer, typename Visitor>
void visitProperties(Layer& layer, Visitor visit)
{
    auto& t = layer.transform;
    visit(t.position, "Position");
    visit(t.scale, "Scale");
    visit(t.rotation_z, "Rotation Z");
    visit(layer.opacity, "Opacity");
    visit(t.anchor_point, "Anchor Point");
    visit(t.orientation, "Orientation");
    visit(t.rotation_x, "Rotation X");
    visit(t.rotation_y, "Rotation Y");
    for (auto& mask : layer.masks) {
        visit(mask.feather, "Mask Feather");
        visit(mask.expansion, "Mask Expansion");
        visit(mask.opacity, "Mask Opacity");
    }
    for (auto& effect : layer.effects)
        for (auto& property : effect.parameters)
            visit(property, property.match_name.c_str());
    for (auto& modifier : layer.modifiers)
        for (auto& property : modifier.parameters)
            visit(property, property.match_name.c_str());
}

QString propertyUnit(const AnimatedProperty& prop, GraphMode mode)
{
    QString base;
    if (prop.match_name.find("opacity") != std::string::npos || prop.match_name.find("scale") != std::string::npos)
        base = QStringLiteral("%");
    else if (prop.match_name.find("rotation") != std::string::npos || prop.match_name.find("orientation") != std::string::npos)
        base = QStringLiteral("\u00b0");
    else if (prop.match_name.find("position") != std::string::npos || prop.match_name.find("anchor") != std::string::npos)
        base = QStringLiteral("px");
    if (mode == GraphMode::Speed)
        return base.isEmpty() ? QStringLiteral("u/s") : (base + QStringLiteral("/s"));
    return base;
}

struct PropertyAddress {
    EntityId comp{};
    EntityId layer{};
    EntityId property{};
};

class EditGraphProperty final : public ICommand {
public:
    EditGraphProperty(PropertyAddress address, AnimatedProperty before, AnimatedProperty after)
        : address_(address), before_(std::move(before)), after_(std::move(after)) {}

    void apply(ProjectState& project) override { replace(project, after_); }
    void revert(ProjectState& project) override { replace(project, before_); }
    bool try_merge(const ICommand&) noexcept override { return false; }

private:
    void replace(ProjectState& project, const AnimatedProperty& replacement) const
    {
        const auto comp = std::ranges::find(project.comps, address_.comp, &CompState::id);
        if (comp == project.comps.end())
            return;
        const auto layer = std::ranges::find(comp->layers, address_.layer, &LayerState::id);
        if (layer == comp->layers.end())
            return;
        visitProperties(*layer, [&](AnimatedProperty& property, const char*) {
            if (property.id == address_.property)
                property = replacement;
        });
    }

    PropertyAddress address_;
    AnimatedProperty before_;
    AnimatedProperty after_;
};

std::size_t componentCount(const PropValue& value)
{
    return std::visit([](const auto& item) -> std::size_t {
        using T = std::decay_t<decltype(item)>;
        if constexpr (std::is_same_v<T, double>)
            return 1;
        else if constexpr (std::is_same_v<T, glm::dvec2> || std::is_same_v<T, glm::dvec3>
                           || std::is_same_v<T, glm::dvec4>)
            return T::length();
        else
            return 0;
    }, value);
}

double channel(const PropValue& value, std::size_t component)
{
    return std::visit([component](const auto& item) -> double {
        using T = std::decay_t<decltype(item)>;
        if constexpr (std::is_same_v<T, double>)
            return item;
        else if constexpr (std::is_same_v<T, glm::dvec2> || std::is_same_v<T, glm::dvec3>
                           || std::is_same_v<T, glm::dvec4>)
            return item[static_cast<glm::length_t>(component)];
        else
            return 0.0;
    }, value);
}

void setChannel(PropValue& value, std::size_t component, double ordinate)
{
    std::visit([=](auto& item) {
        using T = std::decay_t<decltype(item)>;
        if constexpr (std::is_same_v<T, double>)
            item = ordinate;
        else if constexpr (std::is_same_v<T, glm::dvec2> || std::is_same_v<T, glm::dvec3>
                           || std::is_same_v<T, glm::dvec4>)
            item[static_cast<glm::length_t>(component)] = ordinate;
    }, value);
}

std::vector<Keyframe> resolvedKeys(const AnimatedProperty& property)
{
    auto keys = property.keyframes;
    const auto resolution = resolve_roving_times(property);
    for (std::size_t i = 0; i < resolution.times.size(); ++i)
        keys[i].time = resolution.times[i];
    return keys;
}

double tickOffset(TimeTicks time, TimeTicks origin)
{
    return time >= origin ? static_cast<double>(std::uint64_t(time) - std::uint64_t(origin))
                          : -static_cast<double>(std::uint64_t(origin) - std::uint64_t(time));
}

QString number(double value)
{
    return QString::number(std::abs(value) < 1e-9 ? 0.0 : value, 'g', 4);
}

QIcon curveIcon(const BezierTiming& timing)
{
    QPixmap pixmap(44, 20);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(kBorderGrid);
    painter.drawLine(QPointF(2, 17), QPointF(42, 17));
    painter.drawLine(QPointF(2, 17), QPointF(2, 3));
    const auto y = [](double value) { return 14.0 - 9.0 * value; };
    QPainterPath path(QPointF(2, y(0)));
    path.cubicTo(2 + 40 * timing.x1, y(timing.y1), 2 + 40 * timing.x2, y(timing.y2), 42, y(1));
    painter.setPen(QPen(kAccentBlue, 1.4));
    painter.drawPath(path);
    return QIcon(pixmap);
}

struct PlotMarker {
    std::size_t key{};
    std::size_t segment{};
    std::size_t component{};
    std::optional<GraphSide> side;
    QPointF point;
    QPointF anchor;
};

struct PlotCurve {
    std::vector<QPointF> points;
    QColor color;
    std::size_t segment{};
    bool active{true};
    bool reference{false};
};

struct PlotRange {
    TimeTicks origin{};
    double ticks{1};
    double min{};
    double max{1};
};

class CurvePlot final : public QWidget {
public:
    using QWidget::QWidget;
    std::vector<Keyframe> keys;
    std::vector<PlotCurve> curves;
    std::vector<PlotMarker> markers;
    PlotRange range;
    GraphMode mode{GraphMode::Value};
    std::size_t component{};
    std::size_t selectedSegment{};
    std::optional<std::size_t> selectedKey;
    std::set<std::size_t> selectedKeys;
    TimeTicks playhead{};
    TimeTicks workStart{};
    TimeTicks workEnd{};
    QString unit;
    QString dragHud;
    bool embedded{false};
    bool locked{};
    bool gesture{};
    bool marqueeActive{};
    bool panning{};
    QPointF marqueeOrigin;
    QPointF marqueeCurrent;
    QPointF panLast;
    std::function<void(const PlotMarker&, QPointF)> begin;
    std::function<void(QPointF)> move;
    std::function<void(bool)> end;
    std::function<void(std::size_t)> selectSegment;
    std::function<void(TimeTicks)> seek;
    std::function<bool()> canEase;
    std::function<void()> ease;
    std::function<void(double, double)> panBy;
    std::function<void(double, bool, double)> zoomBy;
    std::function<void(const QPoint&)> contextMenuRequested;
    std::function<void()> selectionChanged;

    QRectF chart() const
    {
        if (embedded) {
            return QRectF(rect()).adjusted(0, 8, 0, -6);
        }
        return QRectF(rect()).adjusted(65, 13, -19, -28);
    }

    QPointF toScreen(QPointF p) const
    {
        const auto area = chart();
        const double denomX = std::max(1.0, range.ticks);
        const double denomY = std::max(1e-9, range.max - range.min);
        return {area.left() + p.x() / denomX * area.width(),
                area.bottom() - (p.y() - range.min) / denomY * area.height()};
    }

    QPointF fromScreen(QPointF p) const
    {
        const auto area = chart();
        const double w = std::max(1.0, area.width());
        const double h = std::max(1.0, area.height());
        return {(p.x() - area.left()) / w * range.ticks,
                range.min + (area.bottom() - p.y()) / h * (range.max - range.min)};
    }

protected:
    bool event(QEvent* event) override
    {
        if (event->type() == QEvent::ShortcutOverride) {
            const auto* key = static_cast<QKeyEvent*>(event);
            if (key->key() == Qt::Key_F9 && key->modifiers() == Qt::NoModifier && canEase()) {
                event->accept();
                return true;
            }
        }
        if ((event->type() == QEvent::UngrabMouse || event->type() == QEvent::Hide) && gesture) {
            gesture = false;
            end(false);
        }
        return QWidget::event(event);
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Escape && gesture) {
            gesture = false;
            end(false);
            event->accept();
        } else if (event->key() == Qt::Key_F9 && event->modifiers() == Qt::NoModifier && canEase()) {
            if (!event->isAutoRepeat())
                ease();
            event->accept();
        } else {
            QWidget::keyPressEvent(event);
        }
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), embedded ? kBgTrackOutside : kBgPanel);
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.setFont(uiFont(kSmallFontPx));

        const auto area = chart();
        if (keys.empty() || area.width() < 4 || area.height() < 4) {
            painter.fillRect(area, kBgGraphCanvas);
            painter.setPen(kTextMuted);
            painter.drawText(rect(), Qt::AlignCenter,
                             tr("Select a layer with animated numeric properties"));
            return;
        }

        // Work-area active graph backdrop (#3f3f3f inside work area, #323232 outside, matching ref0_graph1)
        painter.fillRect(area, kBgTrackOutside);
        const double wsX = std::clamp(toScreen({tickOffset(workStart, range.origin), 0}).x(), area.left(), area.right());
        const double weX = std::clamp(toScreen({tickOffset(workEnd, range.origin), 0}).x(), area.left(), area.right());
        if (weX > wsX) {
            painter.fillRect(QRectF(wsX, area.top(), weX - wsX, area.height()), kBgGraphCanvas);
        } else {
            painter.fillRect(area, kBgGraphCanvas);
        }

        // Subtle highlight on active segment
        if (selectedSegment + 1 < keys.size()) {
            const double left = std::clamp(toScreen({tickOffset(keys[selectedSegment].time, range.origin), 0}).x(),
                                           area.left(), area.right());
            const double right = std::clamp(toScreen({tickOffset(keys[selectedSegment + 1].time, range.origin), 0}).x(),
                                            area.left(), area.right());
            if (right > left)
                painter.fillRect(QRectF(left, area.top(), right - left, area.height()), QColor(255, 255, 255, 8));
        }

        // Horizontal grid & Y axis labels (inside left edge in embedded AE mode, or gutter in standalone mode)
        const int valueDivisions = std::clamp(int(area.height() / 34), 2, 7);
        for (int i = 0; i <= valueDivisions; ++i) {
            const double fraction = double(i) / valueDivisions;
            const double val = std::lerp(range.min, range.max, fraction);
            const double y = area.bottom() - fraction * area.height();
            painter.setPen(kBorderGridMinor);
            painter.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
            painter.setPen(kTextMuted);
            const QString txt = number(val);
            if (embedded) {
                if (i > 0 && i < valueDivisions) {
                    painter.drawText(QRectF(area.left() + 6, y - 7, 56, 14),
                                     Qt::AlignLeft | Qt::AlignVCenter, txt);
                }
            } else {
                painter.drawText(QRectF(2, y - 8, area.left() - 10, 16),
                                 Qt::AlignRight | Qt::AlignVCenter, txt);
            }
        }

        // Zero baseline (dashed grey line like AE Speed/Value Graph)
        if (range.min <= 0.0 && range.max >= 0.0) {
            const double zeroY = toScreen({0.0, 0.0}).y();
            painter.setPen(QPen(QColor("#6a6a6a"), 1.0, Qt::DashLine));
            painter.drawLine(QPointF(area.left(), zeroY), QPointF(area.right(), zeroY));
        }

        // Vertical time grid lines
        const int timeDivisions = std::clamp(int(area.width() / 110), 2, 10);
        for (int i = 0; i <= timeDivisions; ++i) {
            const double fraction = double(i) / timeDivisions;
            const double x = area.left() + fraction * area.width();
            painter.setPen(kBorderGridMinor);
            painter.drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));
            if (!embedded) {
                painter.setPen(kTextMuted);
                painter.drawText(QRectF(x - 36, area.bottom() + 4, 72, 17), Qt::AlignCenter,
                                 number(seconds_from_ticks(range.origin) + fraction * range.ticks / kTicksPerSecond) + "s");
            }
        }

        // Units badge at top-left of embedded graph canvas
        if (embedded && !unit.isEmpty()) {
            painter.setPen(kTextSecondary);
            painter.drawText(QRectF(area.left() + 6, area.top() + 2, 70, 14),
                             Qt::AlignLeft | Qt::AlignVCenter, unit);
        }

        painter.save();
        painter.setClipRect(area.adjusted(-6, -6, 6, 6));
        painter.setRenderHint(QPainter::Antialiasing, true);

        // Curves (reference curves first, then inactive, then active curves)
        for (const auto& curve : curves) {
            if (curve.points.size() < 2)
                continue;
            QPainterPath path(toScreen(curve.points.front()));
            for (std::size_t j = 1; j < curve.points.size(); ++j)
                path.lineTo(toScreen(curve.points[j]));
            if (curve.reference) {
                painter.setPen(QPen(curve.color, 1.1, Qt::DashLine));
            } else {
                const double width = curve.active ? 1.75 : 1.15;
                QColor c = curve.color;
                if (!curve.active)
                    c.setAlpha(120);
                painter.setPen(QPen(c, width));
            }
            painter.drawPath(path);
        }

        // Yellow AE Bezier tangent handles with circular knobs
        for (const auto& marker : markers) {
            if (!marker.side)
                continue;
            const auto p = toScreen(marker.point);
            const auto a = toScreen(marker.anchor);
            painter.setPen(QPen(kHandleYellow, 1.15, Qt::SolidLine));
            painter.drawLine(a, p);
            painter.setBrush(kHandleYellow);
            painter.setPen(QPen(kBgWindow, 0.8));
            painter.drawEllipse(p, 3.3, 3.3);
        }

        // Keyframe squares / roving circles (blue when selected, crisp white/grey outline)
        for (const auto& marker : markers) {
            if (marker.side)
                continue;
            const auto p = toScreen(marker.point);
            const bool isSel = (selectedKey == marker.key) || selectedKeys.contains(marker.key);
            const bool isRoving = keys[marker.key].roving && marker.key > 0 && marker.key + 1 < keys.size();
            painter.setPen(QPen(kBgWindow, 1.0));
            painter.setBrush(isSel ? kKeyframeSelected : (isRoving ? kBgGraphCanvas : kKeyframeDefault));
            if (isRoving) {
                painter.setPen(QPen(isSel ? kKeyframeSelected : kKeyframeDefault, 1.3));
                painter.drawEllipse(p, 3.5, 3.5);
            } else {
                painter.drawRect(QRectF(p.x() - 3.5, p.y() - 3.5, 7.0, 7.0));
            }
        }

        // Blue AE CTI playhead line
        const double cursorX = toScreen({tickOffset(playhead, range.origin), 0}).x();
        if (cursorX >= area.left() && cursorX <= area.right()) {
            painter.setRenderHint(QPainter::Antialiasing, false);
            painter.setPen(QPen(kAccentBlue, 1.0));
            painter.drawLine(QPointF(cursorX, area.top()), QPointF(cursorX, area.bottom()));
        }

        // Marquee selection rectangle
        if (marqueeActive) {
            const QRectF box = QRectF(marqueeOrigin, marqueeCurrent).normalized();
            painter.setRenderHint(QPainter::Antialiasing, false);
            painter.fillRect(box, QColor(98, 158, 242, 36));
            painter.setPen(QPen(kAccentBlue, 1.0));
            painter.drawRect(box);
        }

        // Live drag HUD tooltip pill
        if (gesture && !dragHud.isEmpty()) {
            painter.setRenderHint(QPainter::Antialiasing, true);
            const QFontMetrics fm(uiFont(kSmallFontPx));
            const QRect textRect = fm.boundingRect(dragHud).adjusted(-6, -3, 6, 3);
            const QRectF pill(area.right() - textRect.width() - 10, area.top() + 6,
                              textRect.width(), textRect.height());
            painter.fillRect(pill, QColor(24, 24, 24, 220));
            painter.setPen(kBorderControl);
            painter.drawRect(pill);
            painter.setPen(kTextPrimary);
            painter.drawText(pill, Qt::AlignCenter, dragHud);
        }

        painter.restore();
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::RightButton) {
            if (contextMenuRequested)
                contextMenuRequested(event->globalPosition().toPoint());
            return;
        }
        if (event->button() == Qt::MiddleButton
            || (event->button() == Qt::LeftButton && event->modifiers().testFlag(Qt::AltModifier))) {
            panning = true;
            panLast = event->position();
            setCursor(Qt::ClosedHandCursor);
            return;
        }
        if (event->button() != Qt::LeftButton || keys.empty()
            || !chart().adjusted(-6, -6, 6, 6).contains(event->position()))
            return;
        setFocus(Qt::MouseFocusReason);

        const PlotMarker* hit = nullptr;
        double radius = 9.0;
        for (const auto& marker : markers) {
            const auto delta = toScreen(marker.point) - event->position();
            const auto distance = std::hypot(delta.x(), delta.y());
            if (distance < radius) {
                radius = distance;
                hit = &marker;
            }
        }
        if (hit) {
            const auto marker = *hit;
            if (!marker.side && event->modifiers().testFlag(Qt::ShiftModifier)) {
                if (selectedKeys.contains(marker.key))
                    selectedKeys.erase(marker.key);
                else
                    selectedKeys.insert(marker.key);
                selectedKey = marker.key;
                if (selectionChanged)
                    selectionChanged();
                update();
                return;
            }
            if (!marker.side) {
                selectedKeys.clear();
                selectedKeys.insert(marker.key);
            }
            gesture = !locked;
            begin(marker, event->position());
            return;
        }

        // Start marquee box selection on drag; also select segment / seek on click
        marqueeActive = true;
        marqueeOrigin = event->position();
        marqueeCurrent = event->position();

        const double x = fromScreen(event->position()).x();
        const auto next = std::ranges::find_if(keys, [&](const auto& key) {
            return tickOffset(key.time, range.origin) > x;
        });
        if (keys.size() > 1)
            selectSegment(next == keys.begin() ? 0 : std::min<std::size_t>(next - keys.begin() - 1, keys.size() - 2));
        const auto nearest = std::ranges::min_element(keys, {}, [&](const auto& key) {
            return std::abs(tickOffset(key.time, range.origin) - x);
        });
        seek(nearest->time);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (panning) {
            const QPointF delta = event->position() - panLast;
            panLast = event->position();
            if (panBy)
                panBy(delta.x(), delta.y());
            return;
        }
        if (gesture && event->buttons().testFlag(Qt::LeftButton)) {
            move(event->position());
            return;
        }
        if (marqueeActive && event->buttons().testFlag(Qt::LeftButton)) {
            marqueeCurrent = event->position();
            const QRectF box = QRectF(marqueeOrigin, marqueeCurrent).normalized();
            if (box.width() > 3 || box.height() > 3) {
                selectedKeys.clear();
                for (const auto& marker : markers) {
                    if (!marker.side && box.contains(toScreen(marker.point)))
                        selectedKeys.insert(marker.key);
                }
                if (!selectedKeys.empty())
                    selectedKey = *selectedKeys.begin();
            }
            update();
        }
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (panning && (event->button() == Qt::MiddleButton || event->button() == Qt::LeftButton)) {
            panning = false;
            unsetCursor();
            return;
        }
        if (gesture && event->button() == Qt::LeftButton) {
            gesture = false;
            end(true);
            return;
        }
        if (marqueeActive && event->button() == Qt::LeftButton) {
            marqueeActive = false;
            if (selectionChanged)
                selectionChanged();
            update();
        }
    }

    void wheelEvent(QWheelEvent* event) override
    {
        const double steps = event->angleDelta().y() / 120.0;
        if (std::abs(steps) < 1e-4)
            return;
        const double factor = std::pow(1.18, -steps);
        const bool horizontal = event->modifiers().testFlag(Qt::AltModifier)
            || event->modifiers().testFlag(Qt::ControlModifier);
        const auto area = chart();
        const double anchor = area.width() > 1.0
            ? std::clamp((event->position().x() - area.left()) / area.width(), 0.0, 1.0)
            : 0.5;
        if (zoomBy)
            zoomBy(factor, horizontal, anchor);
        event->accept();
    }
};

} // namespace

struct GraphEditorWidget::Impl {
    struct Drag {
        PlotMarker marker;
        QPointF start;
        QPointF origin;
        AnimatedProperty preview;
    };

    struct Preset {
        const char* name;
        BezierTiming timing;
    };

    static constexpr std::array<Preset, 5> kBuiltins{{
        {"Linear", {}},
        {"Easy Ease", easyEase},
        {"Accelerate", {.55, 0, .85, .65}},
        {"Decelerate", {.15, .35, .45, 1}},
        {"Overshoot", {.28, .10, .65, 1.6}},
    }};

    GraphEditorWidget& owner;
    StudioSession& session;
    bool embedded{false};
    bool hasExternalRange{false};
    TimeTicks extStart{0};
    TimeTicks extEnd{kTicksPerSecond};
    bool autoZoomHeight{true};
    bool showRefGraph{false};
    bool showAllProperties{false};
    bool snapEnabled{true};
    std::optional<std::pair<double, double>> manualYRange;

    // Standalone chrome (preserved 100% for studio_graph_test)
    QWidget* standaloneHeader{};
    QWidget* standaloneFooter{};
    QComboBox* properties{};
    QComboBox* modes{};
    QComboBox* components{};
    QComboBox* saved{};
    QLabel* peak{};
    CurvePlot* plot{};
    QPushButton* apply{};
    QPushButton* easeButton{};
    std::vector<QPushButton*> cards;
    std::array<ScrubbableNumberEdit*, 4> controls{};

    // Embedded AE bottom toolbar + popover
    QWidget* aeToolbar{};
    QToolButton* graphTypeBtn{};
    QToolButton* refGraphBtn{};
    QToolButton* snapBtn{};
    QToolButton* autoZoomBtn{};
    QToolButton* presetsBtn{};
    QLabel* aeStatusLabel{};
    QFrame* presetsPopover{};

    std::vector<const AnimatedProperty*> available;
    SceneSnapshotPtr snapshot;
    PropertyAddress address;
    std::optional<Drag> drag;

    Impl(GraphEditorWidget& host, StudioSession& studio, bool isEmbedded)
        : owner(host), session(studio), embedded(isEmbedded)
    {
        owner.setObjectName("LunarGraphEditor");
        auto* layout = new QVBoxLayout(&owner);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);

        // 1. Standalone header (visible when !embedded)
        standaloneHeader = new QWidget(&owner);
        standaloneHeader->setProperty("topStrip", true);
        auto* toolbar = new QHBoxLayout(standaloneHeader);
        toolbar->setContentsMargins(6, 3, 6, 3);
        toolbar->setSpacing(4);
        properties = new QComboBox(standaloneHeader);
        properties->setAccessibleName("Animated property");
        properties->setMinimumContentsLength(12);
        properties->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        modes = new QComboBox(standaloneHeader);
        modes->setAccessibleName("Graph mode");
        modes->addItems({"Value Graph", "Speed Graph"});
        components = new QComboBox(standaloneHeader);
        components->setAccessibleName("Value component");
        peak = new QLabel(standaloneHeader);
        peak->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        peak->setProperty("role", "accent");
        toolbar->addWidget(properties);
        toolbar->addWidget(modes);
        toolbar->addWidget(components);
        toolbar->addStretch();
        toolbar->addWidget(peak);
        layout->addWidget(standaloneHeader);

        // 2. Central CurvePlot canvas
        plot = new CurvePlot(&owner);
        plot->setObjectName("LunarCurvePlot");
        plot->setAccessibleName("Animation curve");
        plot->setMinimumHeight(96);
        plot->setFocusPolicy(Qt::StrongFocus);
        plot->embedded = embedded;
        layout->addWidget(plot, 1);

        // 3. Standalone preset + cubic footer (reused inside popover when embedded!)
        standaloneFooter = new QWidget(&owner);
        standaloneFooter->setProperty("strip", true);
        auto* footerLayout = new QVBoxLayout(standaloneFooter);
        footerLayout->setContentsMargins(6, 4, 6, 4);
        footerLayout->setSpacing(4);

        auto* presets = new QHBoxLayout;
        presets->setSpacing(4);
        for (const auto& preset : kBuiltins) {
            auto* card = new QPushButton(curveIcon(preset.timing), preset.name, standaloneFooter);
            card->setProperty("graphPreset", true);
            card->setIconSize({28, 16});
            card->setMinimumHeight(22);
            card->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
            card->setToolTip(QString("Apply %1 to the selected segment").arg(preset.name));
            cards.push_back(card);
            presets->addWidget(card, 1);
            QObject::connect(card, &QPushButton::clicked, &owner, [this, timing = preset.timing] {
                setControls(timing);
                applyPreset(timing);
            });
        }
        footerLayout->addLayout(presets);

        auto* custom = new QHBoxLayout;
        custom->setSpacing(4);
        constexpr std::array labels{"X1", "Y1", "X2", "Y2"};
        for (std::size_t i = 0; i < controls.size(); ++i) {
            const bool isX = i % 2 == 0;
            auto* field = new ScrubbableNumberEdit(standaloneFooter);
            field->setAccessibleName(QString("Cubic %1").arg(labels[i]));
            field->setDecimals(4);
            field->setRange(isX ? (i == 0 ? .01 : 0) : -10000,
                            isX ? (i == 0 ? 1 : .99) : 10000);
            field->setUnitsPerPixel(isX ? .005 : .01);
            field->setSingleStep(.01);
            field->setMinimumWidth(48);
            field->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
            controls[i] = field;
            auto* label = new QLabel(labels[i], standaloneFooter);
            label->setBuddy(field);
            custom->addWidget(label);
            custom->addWidget(field, 1);
        }
        auto* save = new QPushButton("Save", standaloneFooter);
        save->setToolTip("Save these cubic controls as a reusable preset");
        saved = new QComboBox(standaloneFooter);
        saved->setAccessibleName("Saved cubic presets");
        saved->setMinimumContentsLength(6);
        saved->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        saved->addItem("Saved\u2026");
        apply = new QPushButton("Apply", standaloneFooter);
        apply->setToolTip("Apply the cubic controls to the selected segment");
        easeButton = new QPushButton("Ease Key", standaloneFooter);
        easeButton->setToolTip("Easy Ease the selected key (F9 with graph focus)");
        custom->addWidget(saved);
        custom->addWidget(save);
        custom->addWidget(apply);
        custom->addWidget(easeButton);
        footerLayout->addLayout(custom);
        layout->addWidget(standaloneFooter);

        // 4. Compact AE Graph Editor bottom icon toolbar (visible when embedded)
        aeToolbar = buildAeBottomToolbar();
        layout->addWidget(aeToolbar);

        setControls(easyEase);
        loadPresets();
        applyModeVisibility();

        QObject::connect(save, &QPushButton::clicked, &owner, [this] { savePreset(); });
        QObject::connect(saved, &QComboBox::activated, &owner, [this](int index) {
            const auto list = saved->itemData(index).toList();
            if (list.size() == 4) {
                setControls({list[0].toDouble(), list[1].toDouble(), list[2].toDouble(), list[3].toDouble()});
                saved->setCurrentIndex(index);
            }
        });
        QObject::connect(apply, &QPushButton::clicked, &owner, [this] { applyPreset(readControls()); });
        QObject::connect(easeButton, &QPushButton::clicked, &owner, [this] { easeKey(); });
        QObject::connect(properties, &QComboBox::currentIndexChanged, &owner, [this] { selectProperty(true); });
        QObject::connect(modes, &QComboBox::currentIndexChanged, &owner, [this](int index) {
            setGraphModeInternal(index == 0 ? GraphMode::Value : GraphMode::Speed);
        });
        QObject::connect(components, &QComboBox::currentIndexChanged, &owner, [this](int index) {
            plot->component = std::size_t(std::max(0, index));
            rebuild();
        });
        QObject::connect(&session, &StudioSession::sceneChanged, &owner, [this] { refresh(); });
        QObject::connect(&session, &StudioSession::selectionChanged, &owner, [this] { refresh(); });
        QObject::connect(&session, &StudioSession::propertySelectionChanged, &owner, [this] { syncSessionProperty(); });
        QObject::connect(&session, &StudioSession::timeChanged, &owner, [this] {
            plot->playhead = session.playhead();
            plot->update();
        });

        plot->begin = [this](const auto& marker, QPointF start) { beginDrag(marker, start); };
        plot->move = [this](QPointF position) { updateDrag(position); };
        plot->end = [this](bool accepted) { endDrag(accepted); };
        plot->selectSegment = [this](std::size_t index) {
            plot->selectedSegment = index;
            plot->selectedKey.reset();
            plot->selectedKeys.clear();
            rebuild();
            loadSegmentControls();
        };
        plot->seek = [this](TimeTicks t) { session.seekExact(t); };
        plot->canEase = [this] { return canEaseSelection() && !plot->gesture; };
        plot->ease = [this] { easeKey(); };
        plot->panBy = [this](double dx, double dy) { handlePan(dx, dy); };
        plot->zoomBy = [this](double factor, bool horiz, double anchor) { handleZoom(factor, horiz, anchor); };
        plot->contextMenuRequested = [this](const QPoint& globalPos) { showContextMenu(globalPos); };
        plot->selectionChanged = [this] { updateButtons(); };

        refresh();
    }

    ~Impl()
    {
        if (plot)
            plot->gesture = false;
    }

    QWidget* buildAeBottomToolbar()
    {
        auto* bar = new QWidget(&owner);
        bar->setObjectName("graph-ae-toolbar");
        bar->setProperty("strip", true);
        bar->setFixedHeight(kGraphToolbarHeight);
        auto* row = new QHBoxLayout(bar);
        row->setContentsMargins(4, 0, 6, 0);
        row->setSpacing(2);

        const auto makeBtn = [&](IconId icon, const QString& tip, const QString& name, bool checkable = false) {
            auto* b = new QToolButton(bar);
            b->setObjectName(name);
            b->setProperty("aeFlat", true);
            b->setIcon(makeIcon(icon, 14, kTextSecondary, kAccentBlue));
            b->setIconSize({14, 14});
            b->setFixedSize(20, 18);
            b->setToolTip(tip);
            b->setCheckable(checkable);
            return b;
        };

        // Graph options menu
        auto* optsBtn = makeBtn(IconId::GraphOptions, "Choose which properties are shown in the graph", "graph-options-btn");
        auto* optsMenu = new QMenu(optsBtn);
        auto* showAllAct = optsMenu->addAction("Show All Animated Properties");
        showAllAct->setCheckable(true);
        showAllAct->setChecked(showAllProperties);
        QObject::connect(showAllAct, &QAction::toggled, &owner, [this](bool on) {
            showAllProperties = on;
            rebuild();
        });
        auto* refAct = optsMenu->addAction("Show Reference Graph");
        refAct->setCheckable(true);
        refAct->setChecked(showRefGraph);
        QObject::connect(refAct, &QAction::toggled, &owner, [this](bool on) {
            showRefGraph = on;
            if (refGraphBtn)
                refGraphBtn->setChecked(on);
            rebuild();
        });
        optsBtn->setMenu(optsMenu);
        optsBtn->setPopupMode(QToolButton::InstantPopup);
        row->addWidget(optsBtn);

        // Graph Type menu (Value / Speed)
        graphTypeBtn = makeBtn(IconId::GraphType, "Choose Graph Type and Options (Value / Speed Graph)", "graph-type-btn");
        auto* typeMenu = new QMenu(graphTypeBtn);
        auto* valAct = typeMenu->addAction("Edit Value Graph");
        auto* spdAct = typeMenu->addAction("Edit Speed Graph");
        valAct->setCheckable(true);
        spdAct->setCheckable(true);
        QObject::connect(typeMenu, &QMenu::aboutToShow, &owner, [this, valAct, spdAct] {
            valAct->setChecked(plot->mode == GraphMode::Value);
            spdAct->setChecked(plot->mode == GraphMode::Speed);
        });
        QObject::connect(valAct, &QAction::triggered, &owner, [this] { setGraphModeInternal(GraphMode::Value); });
        QObject::connect(spdAct, &QAction::triggered, &owner, [this] { setGraphModeInternal(GraphMode::Speed); });
        graphTypeBtn->setMenu(typeMenu);
        graphTypeBtn->setPopupMode(QToolButton::InstantPopup);
        row->addWidget(graphTypeBtn);

        // Reference graph toggle
        refGraphBtn = makeBtn(IconId::RefGraph, "Toggle Reference Graph", "graph-ref-btn", true);
        QObject::connect(refGraphBtn, &QToolButton::toggled, &owner, [this, refAct](bool on) {
            showRefGraph = on;
            refAct->setChecked(on);
            rebuild();
        });
        row->addWidget(refGraphBtn);

        auto* sep1 = new QFrame(bar);
        sep1->setFrameShape(QFrame::VLine);
        sep1->setStyleSheet("color: #444444;");
        row->addWidget(sep1);

        // Fit Selected / Fit All / Snap / Auto-Zoom
        auto* fitSelBtn = makeBtn(IconId::FitSelected, "Fit selection to view", "graph-fit-selected");
        QObject::connect(fitSelBtn, &QToolButton::clicked, &owner, [this] { fitSelected(); });
        row->addWidget(fitSelBtn);

        auto* fitAllBtn = makeBtn(IconId::FitAll, "Fit all graphs to view", "graph-fit-all");
        QObject::connect(fitAllBtn, &QToolButton::clicked, &owner, [this] { fitAll(); });
        row->addWidget(fitAllBtn);

        snapBtn = makeBtn(IconId::Snap, "Snap", "graph-snap-btn", true);
        snapBtn->setChecked(snapEnabled);
        QObject::connect(snapBtn, &QToolButton::toggled, &owner, [this](bool on) { snapEnabled = on; });
        row->addWidget(snapBtn);

        autoZoomBtn = makeBtn(IconId::AutoZoom, "Auto-zoom graph height", "graph-auto-zoom-btn", true);
        autoZoomBtn->setChecked(autoZoomHeight);
        QObject::connect(autoZoomBtn, &QToolButton::toggled, &owner, [this](bool on) {
            autoZoomHeight = on;
            if (on)
                manualYRange.reset();
            rebuild();
        });
        row->addWidget(autoZoomBtn);

        auto* sep2 = new QFrame(bar);
        sep2->setFrameShape(QFrame::VLine);
        sep2->setStyleSheet("color: #444444;");
        row->addWidget(sep2);

        // Interpolation conversion buttons (Hold, Linear, Auto Bezier, Easy Ease, Easy Ease In, Easy Ease Out)
        auto* holdBtn = makeBtn(IconId::InterpHold, "Convert selected keyframes to Hold", "graph-interp-hold");
        QObject::connect(holdBtn, &QToolButton::clicked, &owner, [this] { convertSelectedKeys(StudioSession::EaseKind::Hold); });
        row->addWidget(holdBtn);

        auto* linBtn = makeBtn(IconId::InterpLinear, "Convert selected keyframes to Linear", "graph-interp-linear");
        QObject::connect(linBtn, &QToolButton::clicked, &owner, [this] { convertSelectedKeys(StudioSession::EaseKind::Linear); });
        row->addWidget(linBtn);

        auto* autoBtn = makeBtn(IconId::InterpAutoBezier, "Convert selected keyframes to Auto Bezier", "graph-interp-auto");
        QObject::connect(autoBtn, &QToolButton::clicked, &owner, [this] { convertSelectedKeys(StudioSession::EaseKind::AutoBezier); });
        row->addWidget(autoBtn);

        auto* easeBtn = makeBtn(IconId::EasyEase, "Easy Ease (F9)", "graph-easy-ease");
        QObject::connect(easeBtn, &QToolButton::clicked, &owner, [this] { convertSelectedKeys(StudioSession::EaseKind::EasyEase); });
        row->addWidget(easeBtn);

        auto* easeInBtn = makeBtn(IconId::EasyEaseIn, "Easy Ease In (Shift+F9)", "graph-easy-ease-in");
        QObject::connect(easeInBtn, &QToolButton::clicked, &owner, [this] { convertSelectedKeys(StudioSession::EaseKind::EasyEaseIn); });
        row->addWidget(easeInBtn);

        auto* easeOutBtn = makeBtn(IconId::EasyEaseOut, "Easy Ease Out (Cmd+Shift+F9)", "graph-easy-ease-out");
        QObject::connect(easeOutBtn, &QToolButton::clicked, &owner, [this] { convertSelectedKeys(StudioSession::EaseKind::EasyEaseOut); });
        row->addWidget(easeOutBtn);

        auto* sep3 = new QFrame(bar);
        sep3->setFrameShape(QFrame::VLine);
        sep3->setStyleSheet("color: #444444;");
        row->addWidget(sep3);

        // Compact easing presets popover button
        presetsBtn = makeBtn(IconId::Presets, "Easing Presets & Cubic Curve Controls", "graph-presets-popover");
        QObject::connect(presetsBtn, &QToolButton::clicked, &owner, [this] { togglePresetsMenu(); });
        row->addWidget(presetsBtn);

        row->addStretch(1);

        aeStatusLabel = new QLabel(bar);
        aeStatusLabel->setObjectName("graph-ae-status");
        aeStatusLabel->setProperty("role", "muted");
        aeStatusLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row->addWidget(aeStatusLabel);

        return bar;
    }

    void togglePresetsMenu()
    {
        auto* menu = new QMenu(&owner);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        for (const auto& preset : kBuiltins) {
            auto* act = menu->addAction(curveIcon(preset.timing), preset.name);
            QObject::connect(act, &QAction::triggered, &owner, [this, t = preset.timing] {
                setControls(t);
                applyPreset(t);
            });
        }
        menu->addSeparator();
        auto* modeToggle = menu->addAction(plot->mode == GraphMode::Value ? "Switch to Speed Graph" : "Switch to Value Graph");
        QObject::connect(modeToggle, &QAction::triggered, &owner, [this] {
            setGraphModeInternal(plot->mode == GraphMode::Value ? GraphMode::Speed : GraphMode::Value);
        });
        menu->popup(presetsBtn->mapToGlobal(QPoint(0, -menu->sizeHint().height())));
    }

    void applyModeVisibility()
    {
        plot->embedded = embedded;
        standaloneHeader->setVisible(!embedded);
        standaloneFooter->setVisible(!embedded);
        aeToolbar->setVisible(embedded);
    }

    void setGraphModeInternal(GraphMode m)
    {
        if (plot->mode == m)
            return;
        plot->mode = m;
        manualYRange.reset();
        {
            const QSignalBlocker b(modes);
            modes->setCurrentIndex(m == GraphMode::Value ? 0 : 1);
        }
        updateComponents();
        rebuild();
        emit owner.graphModeChanged(m);
    }

    const AnimatedProperty* property() const
    {
        const int index = properties->currentIndex();
        return index < 0 || index >= static_cast<int>(available.size()) ? nullptr : available[std::size_t(index)];
    }

    void syncSessionProperty()
    {
        const EntityId propId = session.selectedProperty();
        if (propId == kInvalidEntityId)
            return;
        for (std::size_t i = 0; i < available.size(); ++i) {
            if (available[i]->id == propId) {
                if (properties->currentIndex() != static_cast<int>(i)) {
                    const QSignalBlocker b(properties);
                    properties->setCurrentIndex(static_cast<int>(i));
                    selectProperty(true);
                }
                return;
            }
        }
    }

    void refresh()
    {
        const auto previous = address;
        const QSignalBlocker blocker(properties);
        drag.reset();
        plot->gesture = false;
        snapshot = session.snapshot();
        address = {snapshot ? snapshot->id : 0, session.selectedLayer(), 0};
        available.clear();
        properties->clear();
        plot->locked = true;
        if (snapshot) {
            plot->workStart = snapshot->work_area_start;
            plot->workEnd = snapshot->work_area_end;
            const auto layer = std::ranges::find(snapshot->layers, address.layer, &LayerState::id);
            if (layer != snapshot->layers.end()) {
                plot->locked = layer->locked;
                visitProperties(*layer, [&](const AnimatedProperty& item, const char* name) {
                    if (item.keyframes.empty() || componentCount(item.base_value) == 0)
                        return;
                    QString nameText = QString::fromUtf8(name);
                    if (properties->findText(nameText) >= 0)
                        nameText += QString(" \u00b7 %1").arg(item.id);
                    properties->addItem(nameText);
                    available.push_back(&item);
                    if (session.selectedProperty() == item.id
                        || (session.selectedProperty() == kInvalidEntityId
                            && previous.comp == address.comp && previous.layer == address.layer
                            && previous.property == item.id)) {
                        properties->setCurrentIndex(properties->count() - 1);
                    }
                });
            }
        }
        properties->setEnabled(!available.empty());
        selectProperty(!property() || previous.comp != address.comp || previous.layer != address.layer
                       || previous.property != property()->id);
    }

    void selectProperty(bool changed)
    {
        address.property = property() ? property()->id : 0;
        if (changed) {
            plot->selectedKey.reset();
            plot->selectedKeys.clear();
            plot->selectedSegment = 0;
            plot->component = 0;
            manualYRange.reset();
            if (const auto* current = property(); current && current->keyframes.size() > 1) {
                const auto keys = resolvedKeys(*current);
                for (std::size_t i = 1; i + 1 < keys.size() && keys[i].time <= session.playhead(); ++i)
                    plot->selectedSegment = i;
            }
        }
        updateComponents();
        rebuild();
        if (changed)
            loadSegmentControls();
    }

    void updateComponents()
    {
        const QSignalBlocker blocker(components);
        components->clear();
        const auto* current = property();
        const auto count = current ? componentCount(current->base_value) : 0;
        constexpr std::array names{"X", "Y", "Z", "W"};
        for (std::size_t i = 0; i < count; ++i)
            components->addItem(names[i]);
        plot->component = count ? std::min(plot->component, count - 1) : 0;
        components->setCurrentIndex(static_cast<int>(plot->component));
        components->setVisible(count > 1 && plot->mode == GraphMode::Value);
    }

    bool canApplySegment(std::size_t index) const
    {
        if (plot->locked || index + 1 >= plot->keys.size())
            return false;
        auto from = plot->keys[index];
        auto to = plot->keys[index + 1];
        return apply_graph_preset(from, to, easyEase);
    }

    bool canEaseSelection() const
    {
        return !plot->locked && !plot->keys.empty();
    }

    void updateButtons()
    {
        const bool segmentEditable = canApplySegment(plot->selectedSegment);
        for (auto* card : cards)
            card->setEnabled(segmentEditable);
        apply->setEnabled(segmentEditable);
        easeButton->setEnabled(canEaseSelection());
    }

    void rebuild()
    {
        const AnimatedProperty* source = drag ? &drag->preview : property();
        plot->keys.clear();
        plot->curves.clear();
        plot->markers.clear();
        plot->playhead = session.playhead();
        plot->dragHud.clear();
        if (!source || source->keyframes.empty()) {
            peak->clear();
            if (aeStatusLabel)
                aeStatusLabel->setText("No animated property");
            updateButtons();
            plot->update();
            return;
        }

        const auto keys = resolvedKeys(*source);
        plot->keys = keys;
        plot->unit = propertyUnit(*source, plot->mode);
        if (keys.size() > 1)
            plot->selectedSegment = std::min(plot->selectedSegment, keys.size() - 2);
        else
            plot->selectedSegment = 0;
        if (plot->selectedKey && *plot->selectedKey >= keys.size())
            plot->selectedKey.reset();

        // Time range: in embedded mode use synchronized Timeline viewRange; standalone fits keys.
        if (embedded && hasExternalRange && extEnd > extStart) {
            plot->range.origin = extStart;
            plot->range.ticks = std::max(1.0, tickOffset(extEnd, extStart));
        } else {
            plot->range.origin = keys.front().time;
            plot->range.ticks = std::max(1.0, tickOffset(keys.back().time, keys.front().time));
            if (keys.size() == 1)
                plot->range.ticks = static_cast<double>(kTicksPerSecond);
        }

        double minY = std::numeric_limits<double>::max();
        double maxY = std::numeric_limits<double>::lowest();
        const auto includeY = [&](double v) {
            if (std::isfinite(v)) {
                minY = std::min(minY, v);
                maxY = std::max(maxY, v);
            }
        };

        const std::size_t compCount = componentCount(source->base_value);
        const bool multiRgb = embedded && plot->mode == GraphMode::Value && compCount > 1;
        const std::size_t activeComp = std::min(plot->component, compCount > 0 ? compCount - 1 : 0);

        const auto samplePropertyCurves = [&](const AnimatedProperty& prop, bool isPrimary) {
            const auto pkeys = resolvedKeys(prop);
            const std::size_t cCount = componentCount(prop.base_value);
            const std::size_t cStart = (plot->mode == GraphMode::Speed) ? 0
                : (isPrimary ? (multiRgb ? 0 : activeComp) : 0);
            const std::size_t cEnd = (plot->mode == GraphMode::Speed) ? 1
                : (isPrimary ? (multiRgb ? cCount : activeComp + 1) : std::min<std::size_t>(cCount, 3));

            for (std::size_t c = cStart; c < cEnd; ++c) {
                const QColor color = plot->mode == GraphMode::Speed
                    ? (isPrimary ? kCurveSpeed : QColor("#5d8c68"))
                    : (cCount > 1 ? axisColor(c) : (isPrimary ? kCurveScalar : kTextMuted));

                for (std::size_t seg = 0; seg + 1 < pkeys.size(); ++seg) {
                    const auto& from = pkeys[seg];
                    const auto& to = pkeys[seg + 1];
                    const double t0 = tickOffset(from.time, plot->range.origin);
                    const double dt = tickOffset(to.time, from.time);
                    PlotCurve curve;
                    curve.color = color;
                    curve.segment = seg;
                    curve.active = isPrimary && (multiRgb ? (c == activeComp || seg == plot->selectedSegment) : true);
                    constexpr int kSamples = 48;
                    curve.points.reserve(kSamples + 1);
                    for (int s = 0; s <= kSamples; ++s) {
                        const double u = double(s) / kSamples;
                        const auto ord = graph_ordinate(from, to, plot->mode, c, u);
                        if (!ord)
                            continue;
                        curve.points.emplace_back(t0 + u * dt, *ord);
                        if (isPrimary || showAllProperties)
                            includeY(*ord);
                    }
                    if (!curve.points.empty())
                        plot->curves.push_back(std::move(curve));
                }
            }
        };

        // Optional simultaneous secondary animated properties (embedded mode when enabled)
        if (embedded && showAllProperties) {
            for (const auto* other : available) {
                if (other != source && other->keyframes.size() > 1)
                    samplePropertyCurves(*other, false);
            }
        }

        // Primary selected property curves
        if (plot->mode == GraphMode::Speed)
            includeY(0.0);
        samplePropertyCurves(*source, true);

        // Keyframe markers & tangent handles for primary property
        const std::size_t mStart = multiRgb ? 0 : activeComp;
        const std::size_t mEnd = multiRgb ? compCount : activeComp + 1;
        for (std::size_t c = mStart; c < mEnd; ++c) {
            for (std::size_t i = 0; i < keys.size(); ++i) {
                const double tx = tickOffset(keys[i].time, plot->range.origin);
                double y = 0.0;
                if (plot->mode == GraphMode::Value) {
                    y = channel(keys[i].value, c);
                } else if (i + 1 < keys.size()) {
                    y = graph_ordinate(keys[i], keys[i + 1], GraphMode::Speed, 0, 0.0).value_or(0.0);
                } else if (i > 0) {
                    y = graph_ordinate(keys[i - 1], keys[i], GraphMode::Speed, 0, 1.0).value_or(0.0);
                }
                includeY(y);
                plot->markers.push_back(PlotMarker{i, std::min(i, keys.size() > 1 ? keys.size() - 2 : 0),
                                                   c, std::nullopt, QPointF(tx, y), QPointF(tx, y)});
            }
        }

        // Handles on the active segment (and selected keyframes)
        for (std::size_t seg = 0; seg + 1 < keys.size(); ++seg) {
            const bool showSegHandles = (seg == plot->selectedSegment)
                || plot->selectedKeys.contains(seg)
                || plot->selectedKeys.contains(seg + 1)
                || (plot->selectedKey && (*plot->selectedKey == seg || *plot->selectedKey == seg + 1));
            if (!showSegHandles)
                continue;
            const auto& from = keys[seg];
            const auto& to = keys[seg + 1];
            const double t0 = tickOffset(from.time, plot->range.origin);
            const double dt = tickOffset(to.time, from.time);
            const std::size_t handleComp = plot->mode == GraphMode::Value ? activeComp : 0;
            for (const auto side : {GraphSide::Outgoing, GraphSide::Incoming}) {
                const auto handle = graph_handle(from, to, side, plot->mode, handleComp);
                if (!handle)
                    continue;
                const QPointF pt(t0 + handle->position * dt, handle->ordinate);
                const std::size_t keyIdx = (side == GraphSide::Outgoing) ? seg : seg + 1;
                const double anchorX = tickOffset(keys[keyIdx].time, plot->range.origin);
                const double anchorY = plot->mode == GraphMode::Value
                    ? channel(keys[keyIdx].value, handleComp)
                    : graph_ordinate(from, to, GraphMode::Speed, 0, side == GraphSide::Outgoing ? 0.0 : 1.0).value_or(0.0);
                if (!drag)
                    includeY(pt.y());
                plot->markers.push_back(PlotMarker{keyIdx, seg, handleComp, side, pt, QPointF(anchorX, anchorY)});
            }
        }

        // Compute Y range (preserving exact 13% padding when auto-zooming so studio_graph_test coordinates stay exact!)
        if (!drag) {
            if (manualYRange && !autoZoomHeight) {
                plot->range.min = manualYRange->first;
                plot->range.max = manualYRange->second;
            } else {
                if (minY > maxY) {
                    minY = 0.0;
                    maxY = 1.0;
                }
                if (std::abs(maxY - minY) < 1e-6) {
                    minY -= 1.0;
                    maxY += 1.0;
                }
                const double pad = (maxY - minY) * 0.13;
                plot->range.min = minY - pad;
                plot->range.max = maxY + pad;
            }
        }

        // Optional Reference Graph (complementary mode scaled cleanly into plot->range)
        if (showRefGraph && keys.size() > 1) {
            const GraphMode refMode = (plot->mode == GraphMode::Value) ? GraphMode::Speed : GraphMode::Value;
            double rMin = std::numeric_limits<double>::max();
            double rMax = std::numeric_limits<double>::lowest();
            std::vector<std::vector<QPointF>> rawSegs;
            for (std::size_t seg = 0; seg + 1 < keys.size(); ++seg) {
                const auto& from = keys[seg];
                const auto& to = keys[seg + 1];
                const double t0 = tickOffset(from.time, plot->range.origin);
                const double dt = tickOffset(to.time, from.time);
                std::vector<QPointF> pts;
                for (int s = 0; s <= 32; ++s) {
                    const double u = double(s) / 32.0;
                    if (const auto ord = graph_ordinate(from, to, refMode, activeComp, u)) {
                        pts.emplace_back(t0 + u * dt, *ord);
                        rMin = std::min(rMin, *ord);
                        rMax = std::max(rMax, *ord);
                    }
                }
                rawSegs.push_back(std::move(pts));
            }
            const double rSpan = std::max(1e-6, rMax - rMin);
            const double ySpan = plot->range.max - plot->range.min;
            for (auto& pts : rawSegs) {
                PlotCurve rc;
                rc.color = kCurveRef;
                rc.reference = true;
                for (const auto& p : pts) {
                    const double norm = (p.y() - rMin) / rSpan;
                    rc.points.emplace_back(p.x(), plot->range.min + (0.15 + 0.70 * norm) * ySpan);
                }
                plot->curves.insert(plot->curves.begin(), std::move(rc));
            }
        }

        // Peak speed & status readout
        double maxSpeed = 0.0;
        for (std::size_t seg = 0; seg + 1 < keys.size(); ++seg)
            maxSpeed = std::max(maxSpeed, graph_peak_speed(keys[seg], keys[seg + 1]));
        const QString peakText = QString("Peak %1 /s").arg(number(maxSpeed));
        peak->setText(peakText);
        if (aeStatusLabel) {
            const QString modeName = plot->mode == GraphMode::Value ? "Value Graph" : "Speed Graph";
            const QString propName = properties->currentText();
            aeStatusLabel->setText(QString("%1  \u00b7  %2  \u00b7  %3").arg(propName, modeName, peakText));
        }
        updateButtons();
        plot->update();
    }

    void beginDrag(const PlotMarker& marker, QPointF start)
    {
        const auto* current = property();
        if (!current)
            return;
        plot->component = marker.component;
        plot->selectedSegment = marker.segment;
        if (!marker.side) {
            plot->selectedKey = marker.key;
            session.seekExact(plot->keys[marker.key].time);
        }
        drag = Drag{marker, start, plot->fromScreen(start), *current};
        rebuild();
    }

    void updateDrag(QPointF position)
    {
        if (!drag)
            return;
        const auto* current = property();
        if (!current)
            return;
        auto edited = *current;
        const auto target = plot->fromScreen(position);
        const auto& marker = drag->marker;
        const auto resolved = resolvedKeys(edited);

        if (marker.side) {
            if (marker.segment + 1 >= resolved.size())
                return;
            const auto& from = resolved[marker.segment];
            const auto& to = resolved[marker.segment + 1];
            const double dt = std::max(1.0, tickOffset(to.time, from.time));
            const double frac = (target.x() - tickOffset(from.time, plot->range.origin)) / dt;
            if (const auto tangent = graph_tangent(from, to, *marker.side, plot->mode,
                                                   marker.component, GraphPoint{frac, target.y()})) {
                auto& key = edited.keyframes[*marker.side == GraphSide::Outgoing ? marker.segment : marker.segment + 1];
                if (*marker.side == GraphSide::Outgoing) {
                    key.out_interp = InterpMode::Bezier;
                    key.out_tangent = *tangent;
                } else {
                    key.in_interp = InterpMode::Bezier;
                    key.in_tangent = *tangent;
                }
                key.roving = false;
                plot->dragHud = QString("Influence %1%  \u00b7  Speed %2")
                                    .arg(tangent->influence * 100.0, 0, 'f', 1)
                                    .arg(number(tangent->speed));
            }
        } else {
            auto& key = edited.keyframes[marker.key];
            if (plot->mode == GraphMode::Value) {
                setChannel(key.value, marker.component, target.y());
            }
            if (!key.roving) {
                TimeTicks nextTime = plot->range.origin + static_cast<TimeTicks>(std::llround(target.x()));
                if (snapshot) {
                    nextTime = std::clamp(nextTime, TimeTicks{0}, snapshot->duration);
                    if (snapEnabled && embedded) {
                        const auto f = frame_from_ticks(nextTime, snapshot->frame_rate);
                        nextTime = ticks_from_frame(f, snapshot->frame_rate);
                    }
                }
                if (marker.key > 0)
                    nextTime = std::max(nextTime, edited.keyframes[marker.key - 1].time + 1);
                if (marker.key + 1 < edited.keyframes.size())
                    nextTime = std::min(nextTime, edited.keyframes[marker.key + 1].time - 1);
                key.time = nextTime;
            }
            const auto updatedResolved = resolve_roving_times(edited);
            if (marker.key < updatedResolved.times.size())
                session.seekExact(updatedResolved.times[marker.key]);
            plot->dragHud = QString("t=%1s  \u00b7  val=%2")
                                .arg(seconds_from_ticks(key.time), 0, 'f', 2)
                                .arg(number(channel(key.value, marker.component)));
        }

        drag->preview = std::move(edited);
        rebuild();
        if (!drag->marker.side)
            loadSegmentControls();
    }

    void endDrag(bool accepted)
    {
        if (!drag)
            return;
        const auto* current = property();
        auto finished = std::move(*drag);
        drag.reset();
        if (accepted && current && finished.preview != *current) {
            const auto committed = finished.preview;
            session.execute(std::make_unique<EditGraphProperty>(address, *current, std::move(finished.preview)));
            if (!finished.marker.side && finished.marker.key < committed.keyframes.size()) {
                const auto resolvedAfter = resolve_roving_times(committed);
                if (finished.marker.key < resolvedAfter.times.size())
                    session.seekExact(resolvedAfter.times[finished.marker.key]);
            }
        } else {
            rebuild();
        }
        loadSegmentControls();
    }

    void handlePan(double dx, double dy)
    {
        const auto area = plot->chart();
        if (area.width() < 4 || area.height() < 4)
            return;
        if (std::abs(dy) > 0.5) {
            autoZoomHeight = false;
            if (autoZoomBtn)
                autoZoomBtn->setChecked(false);
            const double span = plot->range.max - plot->range.min;
            const double shiftY = (dy / area.height()) * span;
            manualYRange = {plot->range.min + shiftY, plot->range.max + shiftY};
        }
        if (embedded && hasExternalRange && std::abs(dx) > 0.5 && snapshot) {
            const double span = static_cast<double>(extEnd - extStart);
            const auto shiftT = static_cast<TimeTicks>(std::llround(-(dx / area.width()) * span));
            TimeTicks ns = std::clamp(extStart + shiftT, TimeTicks{0}, std::max<TimeTicks>(0, snapshot->duration - (extEnd - extStart)));
            TimeTicks ne = ns + (extEnd - extStart);
            emit owner.timeRangeRequested(ns, ne);
        }
        rebuild();
    }

    void handleZoom(double factor, bool horizontal, double anchor)
    {
        if (horizontal && embedded && hasExternalRange && snapshot) {
            const double span = static_cast<double>(extEnd - extStart);
            const double nextSpan = std::clamp(span * factor,
                                               static_cast<double>(kTicksPerSecond / 10),
                                               static_cast<double>(std::max<TimeTicks>(kTicksPerSecond, snapshot->duration)));
            const double focus = static_cast<double>(extStart) + span * anchor;
            TimeTicks ns = static_cast<TimeTicks>(std::llround(focus - nextSpan * anchor));
            ns = std::clamp(ns, TimeTicks{0}, std::max<TimeTicks>(0, snapshot->duration - static_cast<TimeTicks>(nextSpan)));
            TimeTicks ne = std::min(snapshot->duration, ns + static_cast<TimeTicks>(std::llround(nextSpan)));
            if (ne > ns)
                emit owner.timeRangeRequested(ns, ne);
            return;
        }
        autoZoomHeight = false;
        if (autoZoomBtn)
            autoZoomBtn->setChecked(false);
        const double center = 0.5 * (plot->range.min + plot->range.max);
        const double half = std::max(1e-4, 0.5 * (plot->range.max - plot->range.min) * factor);
        manualYRange = {center - half, center + half};
        rebuild();
    }

    void fitSelected()
    {
        manualYRange.reset();
        autoZoomHeight = true;
        if (autoZoomBtn)
            autoZoomBtn->setChecked(true);
        if (embedded && !plot->keys.empty()) {
            TimeTicks t0 = plot->keys.front().time;
            TimeTicks t1 = plot->keys.back().time;
            if (plot->selectedKeys.size() >= 2) {
                t0 = plot->keys[*plot->selectedKeys.begin()].time;
                t1 = plot->keys[*plot->selectedKeys.rbegin()].time;
            } else if (plot->selectedSegment + 1 < plot->keys.size()) {
                t0 = plot->keys[plot->selectedSegment].time;
                t1 = plot->keys[plot->selectedSegment + 1].time;
            }
            const TimeTicks pad = std::max<TimeTicks>(kTicksPerSecond / 4, (t1 - t0) / 8);
            const TimeTicks maxDur = snapshot ? snapshot->duration : t1 + pad;
            emit owner.timeRangeRequested(std::max<TimeTicks>(0, t0 - pad), std::min(maxDur, t1 + pad));
        }
        rebuild();
    }

    void fitAll()
    {
        manualYRange.reset();
        autoZoomHeight = true;
        if (autoZoomBtn)
            autoZoomBtn->setChecked(true);
        if (embedded && snapshot)
            emit owner.timeRangeRequested(0, snapshot->duration);
        rebuild();
    }

    void showContextMenu(const QPoint& globalPos)
    {
        auto* menu = new QMenu(&owner);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        auto* interp = menu->addMenu("Keyframe Interpolation");
        QObject::connect(interp->addAction("Easy Ease (F9)"), &QAction::triggered, &owner,
                         [this] { convertSelectedKeys(StudioSession::EaseKind::EasyEase); });
        QObject::connect(interp->addAction("Easy Ease In"), &QAction::triggered, &owner,
                         [this] { convertSelectedKeys(StudioSession::EaseKind::EasyEaseIn); });
        QObject::connect(interp->addAction("Easy Ease Out"), &QAction::triggered, &owner,
                         [this] { convertSelectedKeys(StudioSession::EaseKind::EasyEaseOut); });
        interp->addSeparator();
        QObject::connect(interp->addAction("Linear"), &QAction::triggered, &owner,
                         [this] { convertSelectedKeys(StudioSession::EaseKind::Linear); });
        QObject::connect(interp->addAction("Hold"), &QAction::triggered, &owner,
                         [this] { convertSelectedKeys(StudioSession::EaseKind::Hold); });
        QObject::connect(interp->addAction("Auto Bezier"), &QAction::triggered, &owner,
                         [this] { convertSelectedKeys(StudioSession::EaseKind::AutoBezier); });
        menu->addSeparator();
        QObject::connect(menu->addAction("Edit Value Graph"), &QAction::triggered, &owner,
                         [this] { setGraphModeInternal(GraphMode::Value); });
        QObject::connect(menu->addAction("Edit Speed Graph"), &QAction::triggered, &owner,
                         [this] { setGraphModeInternal(GraphMode::Speed); });
        menu->addSeparator();
        QObject::connect(menu->addAction("Fit Selection to View"), &QAction::triggered, &owner, [this] { fitSelected(); });
        QObject::connect(menu->addAction("Fit All Graphs to View"), &QAction::triggered, &owner, [this] { fitAll(); });
        menu->popup(globalPos);
    }

    void convertSelectedKeys(StudioSession::EaseKind kind)
    {
        const auto* current = property();
        if (!current || plot->locked || current->keyframes.empty())
            return;
        auto edited = *current;
        std::vector<std::size_t> indices;
        if (!plot->selectedKeys.empty()) {
            indices.assign(plot->selectedKeys.begin(), plot->selectedKeys.end());
        } else if (plot->selectedKey) {
            indices.push_back(*plot->selectedKey);
        } else if (plot->selectedSegment + 1 < edited.keyframes.size()) {
            indices.push_back(plot->selectedSegment);
            indices.push_back(plot->selectedSegment + 1);
        } else {
            indices.push_back(0);
        }

        for (std::size_t idx : indices) {
            if (idx >= edited.keyframes.size())
                continue;
            auto& k = edited.keyframes[idx];
            switch (kind) {
            case StudioSession::EaseKind::EasyEase:
                k.in_interp = k.out_interp = InterpMode::Bezier;
                k.in_tangent = k.out_tangent = {1.0 / 3.0, 0.0};
                k.roving = false;
                break;
            case StudioSession::EaseKind::EasyEaseIn:
                k.in_interp = InterpMode::Bezier;
                k.in_tangent = {1.0 / 3.0, 0.0};
                k.roving = false;
                break;
            case StudioSession::EaseKind::EasyEaseOut:
                k.out_interp = InterpMode::Bezier;
                k.out_tangent = {1.0 / 3.0, 0.0};
                k.roving = false;
                break;
            case StudioSession::EaseKind::Linear:
                k.in_interp = k.out_interp = InterpMode::Linear;
                k.in_tangent = k.out_tangent = {};
                k.roving = false;
                break;
            case StudioSession::EaseKind::Hold:
                k.out_interp = InterpMode::Hold;
                k.roving = false;
                break;
            case StudioSession::EaseKind::AutoBezier:
                k.in_interp = k.out_interp = InterpMode::Bezier;
                k.in_tangent = {0.38, 0.0};
                k.out_tangent = {0.38, 0.0};
                k.roving = false;
                break;
            }
        }
        if (edited != *current)
            session.execute(std::make_unique<EditGraphProperty>(address, *current, std::move(edited)));
    }

    void easeKey()
    {
        const auto* current = property();
        if (!current || plot->locked || current->keyframes.empty())
            return;
        auto edited = *current;
        if (!plot->selectedKeys.empty()) {
            for (std::size_t idx : plot->selectedKeys) {
                if (idx < edited.keyframes.size()) {
                    auto& key = edited.keyframes[idx];
                    key.in_interp = key.out_interp = InterpMode::Bezier;
                    key.in_tangent = key.out_tangent = {};
                    key.roving = false;
                }
            }
        } else if (plot->selectedKey && *plot->selectedKey < edited.keyframes.size()) {
            auto& key = edited.keyframes[*plot->selectedKey];
            key.in_interp = key.out_interp = InterpMode::Bezier;
            key.in_tangent = key.out_tangent = {};
            key.roving = false;
        } else {
            for (auto& key : edited.keyframes) {
                key.in_interp = key.out_interp = InterpMode::Bezier;
                key.in_tangent = key.out_tangent = {};
                key.roving = false;
            }
        }
        if (edited != *current)
            session.execute(std::make_unique<EditGraphProperty>(address, *current, std::move(edited)));
    }

    void applyPreset(const BezierTiming& timing)
    {
        const auto* current = property();
        if (!current || plot->locked || plot->selectedSegment + 1 >= current->keyframes.size())
            return;
        auto edited = *current;
        const auto keys = resolvedKeys(edited);
        auto from = keys[plot->selectedSegment];
        auto to = keys[plot->selectedSegment + 1];
        if (!apply_graph_preset(from, to, timing))
            return;
        edited.keyframes[plot->selectedSegment].out_interp = from.out_interp;
        edited.keyframes[plot->selectedSegment].out_tangent = from.out_tangent;
        edited.keyframes[plot->selectedSegment + 1].in_interp = to.in_interp;
        edited.keyframes[plot->selectedSegment + 1].in_tangent = to.in_tangent;
        if (edited != *current)
            session.execute(std::make_unique<EditGraphProperty>(address, *current, std::move(edited)));
    }

    BezierTiming readControls() const
    {
        return {controls[0]->value(), controls[1]->value(), controls[2]->value(), controls[3]->value()};
    }

    void setControls(const BezierTiming& timing)
    {
        const std::array values{timing.x1, timing.y1, timing.x2, timing.y2};
        for (std::size_t i = 0; i < controls.size(); ++i) {
            const QSignalBlocker blocker(controls[i]);
            controls[i]->setValue(values[i]);
        }
    }

    void loadSegmentControls()
    {
        if (plot->selectedSegment + 1 >= plot->keys.size())
            return;
        const auto& from = plot->keys[plot->selectedSegment];
        const auto& to = plot->keys[plot->selectedSegment + 1];
        const auto out = graph_handle(from, to, GraphSide::Outgoing, GraphMode::Value, plot->component);
        const auto in = graph_handle(from, to, GraphSide::Incoming, GraphMode::Value, plot->component);
        if (!out || !in)
            return;
        const double y0 = channel(from.value, plot->component);
        const double y1 = channel(to.value, plot->component);
        if (std::abs(y1 - y0) > 1e-6)
            setControls({out->position, (out->ordinate - y0) / (y1 - y0),
                         in->position, (in->ordinate - y0) / (y1 - y0)});
    }

    void loadPresets()
    {
        const auto items = QSettings().value("graph/savedCubics").toList();
        for (int i = 0; i < items.size(); ++i) {
            const auto cubic = items[i].toList();
            if (cubic.size() == 4)
                saved->addItem(QString("Preset %1").arg(i + 1), cubic);
        }
    }

    void savePreset()
    {
        const auto timing = readControls();
        const QVariantList cubic{timing.x1, timing.y1, timing.x2, timing.y2};
        QSettings settings;
        auto items = settings.value("graph/savedCubics").toList();
        items.append(QVariant(cubic));
        settings.setValue("graph/savedCubics", items);
        saved->addItem(QString("Preset %1").arg(items.size()), cubic);
        saved->setCurrentIndex(saved->count() - 1);
    }
};

GraphEditorWidget::GraphEditorWidget(StudioSession& session, QWidget* parent, bool embedded)
    : QWidget(parent), impl_(std::make_unique<Impl>(*this, session, embedded)) {}

GraphEditorWidget::~GraphEditorWidget() = default;

void GraphEditorWidget::setEmbeddedMode(bool embedded)
{
    impl_->embedded = embedded;
    impl_->applyModeVisibility();
    impl_->rebuild();
}

bool GraphEditorWidget::isEmbeddedMode() const { return impl_->embedded; }

void GraphEditorWidget::setExternalTimeRange(TimeTicks start, TimeTicks end)
{
    impl_->hasExternalRange = true;
    impl_->extStart = start;
    impl_->extEnd = std::max(start + 1, end);
    if (impl_->embedded)
        impl_->rebuild();
}

void GraphEditorWidget::setGraphMode(GraphMode mode) { impl_->setGraphModeInternal(mode); }
GraphMode GraphEditorWidget::graphMode() const { return impl_->plot->mode; }
void GraphEditorWidget::setShowReferenceGraph(bool show)
{
    impl_->showRefGraph = show;
    if (impl_->refGraphBtn)
        impl_->refGraphBtn->setChecked(show);
    impl_->rebuild();
}
bool GraphEditorWidget::showReferenceGraph() const { return impl_->showRefGraph; }
void GraphEditorWidget::setAutoZoomHeight(bool enabled)
{
    impl_->autoZoomHeight = enabled;
    if (impl_->autoZoomBtn)
        impl_->autoZoomBtn->setChecked(enabled);
    if (enabled)
        impl_->manualYRange.reset();
    impl_->rebuild();
}
bool GraphEditorWidget::autoZoomHeight() const { return impl_->autoZoomHeight; }
void GraphEditorWidget::fitSelectedKeyframes() { impl_->fitSelected(); }
void GraphEditorWidget::fitAllCurves() { impl_->fitAll(); }
