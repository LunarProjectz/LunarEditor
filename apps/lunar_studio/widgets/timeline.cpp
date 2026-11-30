#include "widgets.hpp"
#include "timeline_widget.hpp"
#include "../workspace/session.hpp"
#include "lunar/core/evaluator.hpp"

#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QFontDatabase>
#include <QHelpEvent>
#include <QMenu>
#include <QPaintEvent>
#include <QScrollBar>
#include <QSettings>
#include <QToolTip>
#include <QWheelEvent>

#include <algorithm>
#include <numeric>
#include <unordered_map>

#include <array>

namespace {

using namespace lunar;

constexpr int ruler = 60;
constexpr int rowHeight = 22;
constexpr int footerHeight = 24;
constexpr auto settingsKey = "workspace/timelineColumns";
constexpr std::array headings{"Layer", "Vis", "Shy", "Col", "Q", "FX", "FB", "MB", "Adj", "3D",
                              "Blend", "Matte", "Parent"};
constexpr std::array defaultWidths{154, 28, 28, 28, 24, 28, 28, 28, 30, 28, 76, 88, 88};
constexpr std::array minWidths{82, 24, 24, 24, 22, 24, 24, 24, 26, 24, 50, 59, 54};
constexpr std::array blendNames{"Normal", "Add", "Multiply", "Screen", "Overlay", "Soft Light",
    "Hard Light", "Difference", "Exclusion", "Color Dodge", "Linear Dodge", "Darken",
    "Lighten", "Silhouette Alpha", "Stencil Alpha"};
constexpr std::array matteNames{"None", "Alpha", "Alpha Inverted", "Luma", "Luma Inverted"};

const QColor base("#161618");
const QColor panel("#1e1e22");
const QColor border("#303036");
const QColor accent("#2d8cff");
const QColor text("#ededf1");
const QColor muted("#a8a8b3");

int minimumTimelineWidth()
{
    return std::accumulate(defaultWidths.begin(), defaultWidths.end(), 148);
}

QColor layerColor(LayerKind kind)
{
    switch (kind) {
    case LayerKind::Text: return QColor("#b4a3df");
    case LayerKind::Precomp: return QColor("#78d8cb");
    case LayerKind::Shape: return QColor("#7c9bc9");
    default: return QColor("#82969e");
    }
}

QString revealedProperties(const LayerState& layer, StudioSession::Reveal reveal, TimeTicks time)
{
    using Reveal = StudioSession::Reveal;
    QStringList details;
    const auto show = [&](const QString& name, const AnimatedProperty& property) {
        const auto value = evaluate_property(property, time);
        QString formatted;
        if (const auto* number = std::get_if<double>(&value))
            formatted = QString::number(*number, 'g', 5);
        if (const auto* vector = std::get_if<glm::dvec3>(&value))
            formatted = QString("%1, %2, %3").arg(vector->x).arg(vector->y).arg(vector->z);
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
    return details.join("   ·   ");
}

class LayerEdit final : public ICommand {
public:
    LayerEdit(EntityId comp, LayerState before, LayerState after)
        : comp_(comp), before_(std::move(before)), after_(std::move(after)) {}

    void apply(ProjectState& project) override { replace(project, after_); }
    void revert(ProjectState& project) override { replace(project, before_); }
    bool try_merge(const ICommand&) noexcept override { return false; }

private:
    void replace(ProjectState& project, const LayerState& replacement) const
    {
        auto comp = std::ranges::find(project.comps, comp_, &CompState::id);
        *std::ranges::find(comp->layers, replacement.id, &LayerState::id) = replacement;
    }

    EntityId comp_;
    LayerState before_;
    LayerState after_;
};

void collectKeys(const LayerState& layer, std::vector<TimeTicks>& times)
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

} // namespace

struct TimelineWidget::Impl final : QObject {
    explicit Impl(TimelineWidget& widget, StudioSession& studio)
        : QObject(&widget), view(widget), session(studio), scroll(Qt::Vertical, &widget), details(&widget)
    {
        view.setMinimumSize(minimumTimelineWidth(), 176);
        view.setFocusPolicy(Qt::StrongFocus);
        view.setMouseTracking(true);
        view.setAccessibleName("Composition timeline");
        view.setObjectName("timeline-tracks");
        view.setAttribute(Qt::WA_OpaquePaintEvent);
        view.installEventFilter(this);
        scroll.setObjectName("timeline-row-scroll");
        scroll.setAccessibleName("Timeline rows");
        scroll.setFocusPolicy(Qt::NoFocus);
        scroll.setSingleStep(rowHeight);
        details.setObjectName("timeline-revealed-properties");
        details.setAttribute(Qt::WA_TransparentForMouseEvents);
        details.setStyleSheet("background: #1e1e22; color: #c3dcff; padding-left: 10px;");
        const auto saved = QSettings().value(settingsKey).toList();
        if (saved.size() == static_cast<qsizetype>(widths.size())) {
            for (std::size_t i = 0; i < widths.size(); ++i)
                widths[i] = std::clamp(saved[static_cast<qsizetype>(i)].toInt(), minWidths[i], 300);
            if (track() > minimumTimelineWidth() - 108)
                widths = defaultWidths;
        }

#if defined(Q_OS_MACOS)
        mono = QFont("Menlo");
#elif defined(Q_OS_WIN)
        mono = QFont("Consolas");
#else
        mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
#endif
        mono.setPixelSize(11);
        updateScene();
        connect(&session, &StudioSession::sceneChanged, this, [this] { updateScene(); });
        connect(&session, &StudioSession::timeChanged, this, [this] { refreshDetails(); view.update(); });
        connect(&session, &StudioSession::selectionChanged, this, [this] { refreshDetails(); view.update(); });
        connect(&session, &StudioSession::revealChanged, this, [this] { refreshDetails(); layout(); view.update(); });
        connect(&scroll, &QScrollBar::valueChanged, &view, qOverload<>(&QWidget::update));
    }

    enum class Drag { None, Playhead, Column, In, Out, Parent };

    TimelineWidget& view;
    StudioSession& session;
    QScrollBar scroll;
    QLabel details;
    QFont mono;
    SceneSnapshotPtr comp;
    std::unordered_map<EntityId, int> rows;
    std::unordered_map<EntityId, std::vector<TimeTicks>> keys;
    std::array<int, headings.size()> widths = defaultWidths;
    Drag drag = Drag::None;
    int column = -1;
    int columnStart = 0;
    int pressX = 0;
    EntityId dragLayer = kInvalidEntityId;
    EntityId dragComp = kInvalidEntityId;
    TimeTicks trimTime = 0;
    QPoint pointer;
    int wheelDelta = 0;

    int edge(int columnIndex) const
    {
        return std::accumulate(widths.begin(), widths.begin() + columnIndex, 0);
    }

    int track() const { return edge(static_cast<int>(widths.size())); }
    int start() const { return track() + 10; }
    int right() const { return view.width() - scroll.width(); }
    int span() const { return std::max(1, right() - start() - 16); }
    int bottom() const { return view.height() - (session.reveal() == StudioSession::Reveal::None ? 0 : footerHeight); }

    TimeTicks pixelTicks(int offset) const
    {
        const TimeTicks length = span();
        return comp->duration / length * offset + comp->duration % length * offset / length;
    }

    TimeTicks timeAt(int x) const { return pixelTicks(std::clamp(x - start(), 0, span())); }

    int timeX(TimeTicks time) const
    {
        // Compare against exact pixel boundaries without multiplying an arbitrary tick by the viewport width.
        time = std::clamp(time, TimeTicks{0}, comp->duration);
        int lower = 0;
        int upper = span();
        while (lower < upper) {
            const int mid = std::midpoint(lower, upper);
            if (pixelTicks(mid) < time)
                lower = mid + 1;
            else
                upper = mid;
        }
        if (lower > 0 && time - pixelTicks(lower - 1) < pixelTicks(lower) - time)
            --lower;
        return start() + lower;
    }

    void updateScene()
    {
        const auto next = session.snapshot();
        const bool changedComp = !comp || next->id != comp->id;
        comp = next;
        rows.clear();
        keys.clear();
        for (int i = 0; i < static_cast<int>(comp->layers.size()); ++i)
            rows.emplace(comp->layers[i].id, i);
        if (changedComp)
            scroll.setValue(0);
        refreshDetails();
        layout();
        view.update();
    }

    void refreshDetails()
    {
        const auto selected = rows.find(session.selectedLayer());
        const bool revealed = session.reveal() != StudioSession::Reveal::None;
        if (revealed) {
            const auto value = selected == rows.end() ? QString{}
                : revealedProperties(comp->layers[selected->second], session.reveal(), session.playhead());
            details.setText(value.isEmpty() ? QStringLiteral("No matching properties") : value);
        }
        details.setVisible(revealed);
    }

    void layout()
    {
        const int page = std::max(0, bottom() - ruler);
        const int barWidth = scroll.sizeHint().width();
        scroll.setGeometry(view.width() - barWidth, ruler, barWidth, page);
        scroll.setPageStep(page);
        scroll.setRange(0, std::max(0, static_cast<int>(comp->layers.size()) * rowHeight - page));
        details.setGeometry(0, bottom(), view.width(), footerHeight);
    }

    int rowAt(int y) const
    {
        if (y < ruler || y >= bottom())
            return -1;
        const int index = (y - ruler + scroll.value()) / rowHeight;
        return index < static_cast<int>(comp->layers.size()) ? index : -1;
    }

    int columnAt(int x) const
    {
        int boundary = 0;
        for (int i = 0; i < static_cast<int>(widths.size()); ++i) {
            boundary += widths[i];
            if (x < boundary)
                return i;
        }
        return -1;
    }

    int resizeHandle(QPoint p) const
    {
        if (p.y() < 36 || p.y() >= ruler)
            return -1;
        for (int i = 0; i < static_cast<int>(widths.size()); ++i)
            if (std::abs(p.x() - edge(i + 1)) <= 3)
                return i;
        return -1;
    }

    const std::vector<TimeTicks>& keyTimes(const LayerState& layer)
    {
        auto [entry, inserted] = keys.try_emplace(layer.id);
        if (inserted)
            collectKeys(layer, entry->second);
        return entry->second;
    }

    QString layerName(EntityId id) const
    {
        const auto row = rows.find(id);
        return row == rows.end() ? QStringLiteral("—") : QString::fromStdString(comp->layers[row->second].name);
    }

    template<class Apply>
    void edit(EntityId compId, EntityId id, Apply apply)
    {
        const auto row = rows.find(id);
        if (compId != comp->id || row == rows.end())
            return;
        const auto& before = comp->layers[row->second];
        if (before.locked)
            return;
        auto after = before;
        apply(after);
        if (before != after)
            session.execute(std::make_unique<LayerEdit>(compId, before, std::move(after)));
    }

    bool canLink(EntityId from, EntityId to, EntityId LayerState::*link) const
    {
        while (to != kInvalidEntityId) {
            if (to == from)
                return false;
            const auto row = rows.find(to);
            if (row == rows.end())
                return false;
            to = comp->layers[row->second].*link;
        }
        return true;
    }

    void showPicker(const LayerState& layer, int cell, QPoint position)
    {
        if (layer.locked)
            return;
        const auto id = layer.id;
        const auto compId = comp->id;
        auto* menu = new QMenu(&view);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
        const auto add = [&](QMenu* target, const QString& name, bool checked, auto apply) {
            auto* action = target->addAction(name);
            action->setCheckable(true);
            action->setChecked(checked);
            connect(action, &QAction::triggered, this, [this, compId, id, apply] { edit(compId, id, apply); });
        };
        if (cell == 10) {
            for (std::size_t i = 0; i < blendNames.size(); ++i) {
                const auto mode = static_cast<BlendMode>(i);
                add(menu, blendNames[i], layer.blend == mode, [mode](LayerState& item) { item.blend = mode; });
            }
        } else {
            const bool parent = cell == 12;
            const auto link = parent ? &LayerState::parent_id : &LayerState::track_matte_layer_id;
            add(menu, "None", layer.*link == kInvalidEntityId, [link, parent](LayerState& item) {
                item.*link = kInvalidEntityId;
                if (!parent)
                    item.mode = TrackMatteMode::None;
            });
            for (const auto& candidate : comp->layers) {
                const auto target = candidate.id;
                if (!canLink(id, target, link))
                    continue;
                const auto name = layerName(target);
                if (parent) {
                    add(menu, name, layer.parent_id == target, [this, target](LayerState& item) {
                        if (canLink(item.id, target, &LayerState::parent_id))
                            item.parent_id = target;
                    });
                } else {
                    auto* modes = menu->addMenu(name);
                    for (std::size_t i = 1; i < matteNames.size(); ++i) {
                        const auto mode = static_cast<TrackMatteMode>(i);
                        add(modes, matteNames[i], layer.track_matte_layer_id == target && layer.mode == mode,
                            [this, target, mode](LayerState& item) {
                                if (canLink(item.id, target, &LayerState::track_matte_layer_id)) {
                                    item.track_matte_layer_id = target;
                                    item.mode = mode;
                                }
                            });
                    }
                }
            }
        }
        menu->popup(view.mapToGlobal(position));
    }

    void paint(const QRect& dirty)
    {
        QPainter painter(&view);
        painter.fillRect(dirty, base);
        painter.fillRect(QRect(0, 0, track(), bottom()), panel);
        painter.setFont(mono);
        const QFontMetrics metrics(mono);
        const auto label = [&](QRect box, const QString& value, QColor color = muted,
                               Qt::Alignment alignment = Qt::AlignLeft) {
            painter.setPen(color);
            painter.drawText(box, alignment | Qt::AlignVCenter,
                             metrics.elidedText(value, Qt::ElideRight, std::max(0, box.width())));
        };
        const auto line = [&](int x1, int y1, int x2, int y2, QColor color = border) {
            painter.setPen(color);
            painter.drawLine(x1, y1, x2, y2);
        };

        const auto frame = frame_from_ticks(session.playhead(), comp->frame_rate);
        const auto rate = comp->frame_rate;
        const auto fps = std::max<std::int64_t>(1, (std::int64_t{rate.numerator} + rate.denominator / 2) / rate.denominator);
        const auto seconds = frame / fps;
        const auto code = QString("%1:%2:%3:%4").arg(seconds / 3600, 2, 10, QChar('0'))
            .arg(seconds / 60 % 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0'))
            .arg(frame % fps, 2, 10, QChar('0'));
        label(QRect(10, 0, 115, 35), code, accent);
        label(QRect(126, 0, track() - 136, 35),
              QString("%1  /  %2 fps").arg(QString::fromStdString(comp->name)).arg(rate.value()));
        line(0, 35, right(), 35);

        for (int i = 0; i < static_cast<int>(widths.size()); ++i) {
            const QRect cell(edge(i), 36, widths[i], ruler - 36);
            label(i == 0 ? cell.adjusted(5, 0, -3, 0) : cell, headings[i],
                  muted, i == 0 ? Qt::AlignLeft : Qt::AlignHCenter);
            line(cell.right(), 39, cell.right(), ruler - 4);
        }

        const int segments = std::max(1, span() / 85);
        for (int i = 0; i <= segments; ++i) {
            const int x = start() + (span() * i / segments);
            line(x, ruler - 8, x, bottom());
            if (i < segments)
                label(QRect(x + 4, 35, 80, 18), QString("%1s").arg(seconds_from_ticks(timeAt(x)), 0, 'g', 4));
        }
        const int workStart = timeX(comp->work_area_start);
        const int workEnd = timeX(comp->work_area_end);
        painter.fillRect(QRect(workStart, 19, workEnd - workStart, 4), QColor("#364b6b"));
        painter.fillRect(QRect(workStart, 17, 3, 8), accent);
        painter.fillRect(QRect(workEnd - 2, 17, 3, 8), accent);

        const auto layerCount = static_cast<int>(comp->layers.size());
        const int first = std::clamp((std::max(ruler, dirty.top()) - ruler + scroll.value()) / rowHeight,
                                     0, layerCount);
        const int last = std::clamp((std::min(bottom(), dirty.bottom() + 1) - ruler + scroll.value()
                                     + rowHeight - 1) / rowHeight, first, layerCount);
        painter.save();
        painter.setClipRect(QRect(0, ruler, right(), std::max(0, bottom() - ruler)));
        for (int i = first; i < last; ++i) {
            const auto& layer = comp->layers[i];
            const int y = ruler + i * rowHeight - scroll.value();
            const bool selected = layer.id == session.selectedLayer();
            const auto color = layerColor(layer.kind);
            painter.fillRect(QRect(0, y, track(), rowHeight), selected ? QColor("#26374e")
                : i % 2 == 0 ? QColor("#202024") : panel);
            if (selected)
                painter.fillRect(QRect(0, y, 2, rowHeight), accent);
            line(0, y + rowHeight - 1, right(), y + rowHeight - 1);
            label(QRect(7, y, 26, rowHeight), QString::number(i + 1), muted, Qt::AlignRight);
            painter.fillRect(QRect(39, y + 7, 8, 8), color);
            label(QRect(53, y, widths[0] - 57, rowHeight), QString::fromStdString(layer.name), text);
            const std::array states{layer.enabled, layer.shy, layer.collapse_transformations,
                layer.quality == LayerQuality::Best,
                layer.effects_enabled, layer.frame_blend, layer.motion_blur,
                layer.kind == LayerKind::Adjustment, layer.three_d};
            for (int s = 0; s < static_cast<int>(states.size()); ++s) {
                const int cell = s + 1;
                const auto symbol = s == 3 ? (states[s] ? "B" : "D") : (states[s] ? "●" : "·");
                label(QRect(edge(cell), y, widths[cell], rowHeight), symbol,
                      states[s] ? accent : muted, Qt::AlignHCenter);
            }
            const auto blend = QString::fromLatin1(blendNames[static_cast<std::size_t>(layer.blend)]);
            const auto matte = layer.track_matte_layer_id == kInvalidEntityId ? QStringLiteral("—")
                : QString("%1 · %2").arg(matteNames[static_cast<std::size_t>(layer.mode)],
                                         layerName(layer.track_matte_layer_id));
            label(QRect(edge(10) + 5, y, widths[10] - 9, rowHeight), blend);
            label(QRect(edge(11) + 5, y, widths[11] - 9, rowHeight), matte);
            label(QRect(edge(12) + 5, y, widths[12] - 25, rowHeight), layerName(layer.parent_id));
            label(QRect(track() - 19, y, 16, rowHeight), "↗", accent, Qt::AlignHCenter);

            const bool trimming = dragLayer == layer.id && dragComp == comp->id;
            const int left = timeX(trimming && drag == Drag::In ? trimTime : layer.in_point);
            const int end = timeX(trimming && drag == Drag::Out ? trimTime : layer.out_point);
            QColor fill = color;
            fill.setAlpha(selected ? 125 : 65);
            const QRect clip(left, y + 4, std::max(1, end - left), 14);
            painter.fillRect(clip, fill);
            painter.fillRect(QRect(left, y + 4, clip.width(), 1), color);
            if (clip.width() > 20)
                label(clip.adjusted(12, 0, -5, 0), QString::fromStdString(layer.name), text);
            int previousX = -1;
            for (const auto time : keyTimes(layer)) {
                if (time < 0 || time > comp->duration)
                    continue;
                const int x = timeX(time);
                if (x == previousX && time != session.playhead())
                    continue;
                previousX = x;
                const int center = y + rowHeight / 2;
                painter.setPen(base);
                painter.setBrush(time == session.playhead() ? accent : QColor("#dae1f0"));
                painter.drawPolygon(QPolygon{{x, center - 5}, {x + 5, center},
                                              {x, center + 5}, {x - 5, center}});
            }
        }
        if (drag == Drag::Parent && dragComp == comp->id && rows.contains(dragLayer)) {
            const int y = ruler + rows.at(dragLayer) * rowHeight - scroll.value() + rowHeight / 2;
            line(track() - 10, y, pointer.x(), pointer.y(), accent);
        }
        painter.restore();
        line(track(), 0, track(), bottom());
        const int playhead = timeX(session.playhead());
        line(playhead, ruler - 5, playhead, bottom(), accent);
        painter.setPen(Qt::NoPen);
        painter.setBrush(accent);
        painter.drawPolygon(QPolygon{{playhead - 5, ruler - 9}, {playhead + 5, ruler - 9},
                                     {playhead + 5, ruler - 4}, {playhead, ruler + 1},
                                     {playhead - 5, ruler - 4}});
    }

    bool press(QMouseEvent& event)
    {
        if (event.button() != Qt::LeftButton)
            return false;
        const auto p = event.position().toPoint();
        view.setFocus(Qt::MouseFocusReason);
        pressX = p.x();
        column = resizeHandle(p);
        if (column >= 0) {
            drag = Drag::Column;
            columnStart = widths[column];
            return true;
        }
        if (p.x() >= start() - 5 && p.y() < ruler) {
            drag = Drag::Playhead;
            session.seek(timeAt(p.x()));
            return true;
        }
        const int row = rowAt(p.y());
        if (row < 0)
            return true;
        const auto snapshot = comp;
        const auto& layer = snapshot->layers[row];
        session.selectLayer(layer.id);
        const int cell = columnAt(p.x());
        if (cell > 0 && cell < 10) {
            if (cell == 8) {
                edit(snapshot->id, layer.id, [](LayerState& item) {
                    if (item.kind == LayerKind::Solid)
                        item.kind = LayerKind::Adjustment;
                    else if (item.kind == LayerKind::Adjustment)
                        item.kind = LayerKind::Solid;
                });
            } else {
                session.toggleLayerSwitch(cell - 1);
            }
            return true;
        }
        if (cell == 12 && p.x() >= track() - 19 && !layer.locked) {
            drag = Drag::Parent;
            dragLayer = layer.id;
            dragComp = snapshot->id;
            pointer = p;
            view.update();
            return true;
        }
        if (cell >= 10) {
            showPicker(layer, cell, p);
            return true;
        }
        if (p.x() < start() - 5)
            return true;

        const int left = timeX(layer.in_point);
        const int end = timeX(layer.out_point);
        const int center = ruler + row * rowHeight - scroll.value() + rowHeight / 2;
        // Keep diamonds selectable at the endpoints and expose trim in the upper/lower part of the bar.
        if (std::abs(p.y() - center) <= 4) {
            const auto& times = keyTimes(layer);
            const auto first = std::ranges::lower_bound(times, timeAt(p.x() - 5));
            TimeTicks nearest{};
            int distance = 6;
            for (auto it = first; it != times.end() && *it <= snapshot->duration; ++it) {
                const int x = timeX(*it);
                if (x > p.x() + 4)
                    break;
                const int delta = std::abs(x - p.x());
                if (delta < distance) {
                    nearest = *it;
                    distance = delta;
                }
            }
            if (distance <= 4) {
                session.seekExact(nearest);
                return true;
            }
        }
        const int fromIn = std::abs(p.x() - left);
        const int fromOut = std::abs(p.x() - end);
        if (!layer.locked && std::min(fromIn, fromOut) <= 5) {
            drag = fromIn <= fromOut ? Drag::In : Drag::Out;
            dragLayer = layer.id;
            dragComp = snapshot->id;
            trimTime = drag == Drag::In ? layer.in_point : layer.out_point;
        } else {
            session.seek(timeAt(p.x()));
        }
        return true;
    }

    void move(QPoint point)
    {
        switch (drag) {
        case Drag::Column: {
            const int maximum = minimumTimelineWidth() - 108 - (track() - widths[column]);
            widths[column] = std::clamp(columnStart + point.x() - pressX, minWidths[column], std::min(300, maximum));
            break;
        }
        case Drag::Playhead:
            session.seek(timeAt(point.x()));
            return;
        case Drag::In:
        case Drag::Out: {
            if (dragComp != comp->id || !rows.contains(dragLayer))
                return;
            const auto& layer = comp->layers[rows.at(dragLayer)];
            const auto fps = comp->frame_rate;
            const auto time = ticks_from_frame(frame_from_ticks(timeAt(point.x()), fps), fps);
            if (point.x() == pressX)
                trimTime = drag == Drag::In ? layer.in_point : layer.out_point;
            else if (drag == Drag::In)
                trimTime = std::clamp(time, TimeTicks{0}, std::max<TimeTicks>(0, layer.out_point));
            else
                trimTime = std::clamp(time, layer.in_point, std::max(layer.in_point, comp->duration));
            break;
        }
        case Drag::Parent:
            pointer = point;
            break;
        case Drag::None:
            view.setCursor(resizeHandle(point) >= 0 ? Qt::SplitHCursor : Qt::ArrowCursor);
            return;
        }
        view.update();
    }

    bool release(QMouseEvent& event)
    {
        if (event.button() != Qt::LeftButton || drag == Drag::None)
            return false;
        const auto p = event.position().toPoint();
        move(p);
        const auto action = std::exchange(drag, Drag::None);
        const auto id = std::exchange(dragLayer, kInvalidEntityId);
        const auto compId = std::exchange(dragComp, kInvalidEntityId);
        if (action == Drag::Column) {
            QVariantList saved;
            for (const auto width : widths)
                saved.append(width);
            QSettings().setValue(settingsKey, saved);
        } else if (action == Drag::In || action == Drag::Out) {
            edit(compId, id, [this, action](LayerState& layer) {
                (action == Drag::In ? layer.in_point : layer.out_point) = trimTime;
            });
        } else if (action == Drag::Parent) {
            const int row = rowAt(p.y());
            if (row >= 0 && p.x() >= 0 && p.x() < right()) {
                const auto target = comp->layers[row].id;
                if (canLink(id, target, &LayerState::parent_id))
                    edit(compId, id, [target](LayerState& layer) { layer.parent_id = target; });
            }
        }
        view.update();
        return true;
    }

    bool eventFilter(QObject*, QEvent* event) override
    {
        switch (event->type()) {
        case QEvent::Paint:
            paint(static_cast<QPaintEvent*>(event)->rect());
            return true;
        case QEvent::Resize:
            layout();
            break;
        case QEvent::MouseButtonPress:
            return press(*static_cast<QMouseEvent*>(event));
        case QEvent::MouseMove:
            move(static_cast<QMouseEvent*>(event)->position().toPoint());
            return drag != Drag::None;
        case QEvent::MouseButtonRelease:
            return release(*static_cast<QMouseEvent*>(event));
        case QEvent::ToolTip: {
            auto* tip = static_cast<QHelpEvent*>(event);
            const int cell = columnAt(tip->pos().x());
            if (cell == 4 && tip->pos().y() >= 36) {
                const int row = rowAt(tip->pos().y());
                const QString description = "Click to toggle Best or Draft mask quality. "
                                            "Draft uses fewer subdivisions for curved masks.";
                const QString tooltip = row < 0 ? description
                    : QString("%1 — %2").arg(comp->layers[row].quality == LayerQuality::Best
                          ? "Best" : "Draft", description);
                QToolTip::showText(tip->globalPos(), tooltip, &view);
                return true;
            }
            break;
        }
        case QEvent::Wheel: {
            auto* wheel = static_cast<QWheelEvent*>(event);
            if (!wheel->pixelDelta().isNull()) {
                scroll.setValue(scroll.value() - wheel->pixelDelta().y());
            } else {
                wheelDelta += wheel->angleDelta().y();
                scroll.setValue(scroll.value() - (wheelDelta / 120) * rowHeight * 3);
                wheelDelta %= 120;
            }
            return true;
        }
        case QEvent::UngrabMouse:
        case QEvent::Hide:
            drag = Drag::None;
            dragLayer = kInvalidEntityId;
            view.update();
            break;
        default:
            break;
        }
        return false;
    }
};

TimelineWidget::TimelineWidget(StudioSession& session, QWidget* parent)
    : QWidget(parent), impl_(std::make_unique<Impl>(*this, session)) {}

TimelineWidget::~TimelineWidget() = default;

void TimelineWidget::resetColumns()
{
    impl_->widths = defaultWidths;
    QSettings().remove(settingsKey);
    update();
}

QWidget* makeTimeline(StudioSession& session)
{
    return new TimelineWidget(session);
}
