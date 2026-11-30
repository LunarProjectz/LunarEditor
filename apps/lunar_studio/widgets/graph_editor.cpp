#include "graph_editor.hpp"

#include "scrubbable_number_edit.hpp"
#include "../workspace/session.hpp"
#include "lunar/core/graph_curve.hpp"

#include <QComboBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using namespace lunar;

constexpr BezierTiming easyEase{1.0 / 3.0, 0.0, 2.0 / 3.0, 1.0};
const QColor ink("#d7e1f2");
const QColor muted("#91a0b7");
const QColor cyan("#7bdcff");
const QColor amber("#ffd390");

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
    // Subtract in the unsigned domain to preserve short intervals at large ticks.
    return time >= origin ? static_cast<double>(std::uint64_t(time) - std::uint64_t(origin))
                          : -static_cast<double>(std::uint64_t(origin) - std::uint64_t(time));
}

QString number(double value)
{
    return QString::number(std::abs(value) < 1e-9 ? 0.0 : value, 'g', 4);
}

QIcon curveIcon(const BezierTiming& timing)
{
    QPixmap pixmap(62, 26);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QColor("#364155"));
    painter.drawLine(QPointF(3, 22), QPointF(59, 22));
    painter.drawLine(QPointF(3, 22), QPointF(3, 4));
    const auto y = [](double value) { return 16 - 11 * value; };
    QPainterPath path(QPointF(3, y(0)));
    path.cubicTo(3 + 56 * timing.x1, y(timing.y1), 3 + 56 * timing.x2, y(timing.y2), 59, y(1));
    painter.setPen(QPen(cyan, 1.5));
    painter.drawPath(path);
    return QIcon(pixmap);
}

struct PlotMarker {
    std::size_t key;
    std::size_t segment;
    std::optional<GraphSide> side;
    QPointF point;
    QPointF anchor;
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
    std::vector<std::vector<QPointF>> curves;
    std::vector<PlotMarker> markers;
    PlotRange range;
    GraphMode mode{GraphMode::Value};
    std::size_t component{};
    std::size_t selectedSegment{};
    std::optional<std::size_t> selectedKey;
    TimeTicks playhead{};
    bool locked{};
    bool gesture{};
    std::function<void(const PlotMarker&, QPointF)> begin;
    std::function<void(QPointF)> move;
    std::function<void(bool)> end;
    std::function<void(std::size_t)> selectSegment;
    std::function<void(TimeTicks)> seek;
    std::function<bool()> canEase;
    std::function<void()> ease;

    QRectF chart() const { return QRectF(rect()).adjusted(65, 13, -20, -29); }
    QPointF toScreen(QPointF p) const
    {
        const auto area = chart();
        return {area.left() + p.x() / range.ticks * area.width(),
                area.bottom() - (p.y() - range.min) / (range.max - range.min) * area.height()};
    }
    QPointF fromScreen(QPointF p) const
    {
        const auto area = chart();
        return {(p.x() - area.left()) / area.width() * range.ticks,
                range.min + (area.bottom() - p.y()) / area.height() * (range.max - range.min)};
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
        painter.fillRect(rect(), QColor("#121721"));
        painter.setRenderHint(QPainter::Antialiasing);
        const auto area = chart();
        if (keys.empty() || area.width() < 4 || area.height() < 4) {
            painter.setPen(muted);
            painter.drawText(rect(), Qt::AlignCenter, tr("Select a layer with animated numeric properties"));
            return;
        }

        painter.fillRect(area, QColor("#171e2b"));
        if (selectedSegment + 1 < keys.size()) {
            const double left = toScreen({tickOffset(keys[selectedSegment].time, range.origin), 0}).x();
            const double right = toScreen({tickOffset(keys[selectedSegment + 1].time, range.origin), 0}).x();
            painter.fillRect(QRectF(left, area.top(), right - left, area.height()), QColor("#202b3e"));
        }
        const int timeDivisions = std::clamp(int(area.width() / 95), 1, 9);
        const int valueDivisions = std::clamp(int(area.height() / 26), 1, 7);
        for (int i = 0; i <= valueDivisions; ++i) {
            const double fraction = double(i) / valueDivisions;
            const double y = area.bottom() - fraction * area.height();
            painter.setPen(QColor("#303b4f"));
            painter.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
            painter.setPen(muted);
            painter.drawText(QRectF(2, y - 8, area.left() - 10, 16), Qt::AlignRight | Qt::AlignVCenter,
                             number(std::lerp(range.min, range.max, fraction)));
        }
        for (int i = 0; i <= timeDivisions; ++i) {
            const double fraction = double(i) / timeDivisions;
            const double x = area.left() + fraction * area.width();
            painter.setPen(QColor("#303b4f"));
            painter.drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));
            painter.setPen(muted);
            painter.drawText(QRectF(x - 36, area.bottom() + 4, 72, 17), Qt::AlignCenter,
                             number(seconds_from_ticks(range.origin) + fraction * range.ticks / kTicksPerSecond) + " s");
        }

        painter.setClipRect(area.adjusted(-6, -6, 6, 6));
        const double cursor = toScreen({tickOffset(playhead, range.origin), 0}).x();
        if (cursor >= area.left() && cursor <= area.right()) {
            painter.setPen(QPen(amber, 1, Qt::DashLine));
            painter.drawLine(QPointF(cursor, area.top()), QPointF(cursor, area.bottom()));
        }
        for (std::size_t i = 0; i < curves.size(); ++i) {
            if (curves[i].empty())
                continue;
            QPainterPath path(toScreen(curves[i].front()));
            for (const auto& point : curves[i])
                path.lineTo(toScreen(point));
            painter.setPen(QPen(i == selectedSegment ? cyan : QColor("#5799b5"), 2));
            painter.drawPath(path);
        }
        for (const auto& marker : markers) {
            if (!marker.side)
                continue;
            const auto p = toScreen(marker.point);
            painter.setPen(QPen(cyan, 1, mode == GraphMode::Speed ? Qt::DotLine : Qt::SolidLine));
            painter.drawLine(toScreen(marker.anchor), p);
            painter.setBrush(QColor("#121721"));
            painter.setPen(QPen(cyan, 1.5));
            painter.drawEllipse(p, 4, 4);
        }
        for (const auto& marker : markers) {
            if (marker.side)
                continue;
            const auto p = toScreen(marker.point);
            painter.setPen(QPen(ink, 1));
            painter.setBrush(selectedKey == marker.key ? amber : keys[marker.key].roving ? QColor("#171e2b") : ink);
            if (keys[marker.key].roving && marker.key > 0 && marker.key + 1 < keys.size())
                painter.drawEllipse(p, 4, 4);
            else
                painter.drawPolygon(QPolygonF{p + QPointF(0, -5), p + QPointF(5, 0),
                                               p + QPointF(0, 5), p + QPointF(-5, 0)});
        }
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton || keys.empty()
            || !chart().adjusted(-6, -6, 6, 6).contains(event->position()))
            return;
        setFocus(Qt::MouseFocusReason);
        const PlotMarker* hit = nullptr;
        double radius = 9;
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
            gesture = !locked;
            begin(marker, event->position());
            return;
        }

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
        if (gesture && event->buttons().testFlag(Qt::LeftButton))
            move(event->position());
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (gesture && event->button() == Qt::LeftButton) {
            gesture = false;
            end(true);
        }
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

    StudioSession& session;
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
    std::vector<const AnimatedProperty*> available;
    SceneSnapshotPtr snapshot;
    PropertyAddress address;
    std::optional<Drag> drag;

    Impl(GraphEditorWidget& owner, StudioSession& studio) : session(studio)
    {
        owner.setObjectName("LunarGraphEditor");
        owner.setStyleSheet(R"(
            QWidget#LunarGraphEditor { background: #1b202b; }
            QPushButton, QDoubleSpinBox {
                color: #d7e1f2; background: #252e3e; border: 1px solid #3c4a60;
                border-radius: 4px; padding: 3px 7px;
            }
            QPushButton:hover { background: #303c50; }
            QPushButton:focus, QDoubleSpinBox:focus { border-color: #7bdcff; }
            QPushButton:pressed { background: #172431; }
            QPushButton:disabled { color: #7d879a; background: #202633; }
            QPushButton[graphPreset="true"] { text-align: left; }
            QDoubleSpinBox QLineEdit { border: none; background: transparent; padding: 0; }
        )");
        auto* layout = new QVBoxLayout(&owner);
        layout->setContentsMargins(8, 6, 8, 6);
        layout->setSpacing(5);
        auto* toolbar = new QHBoxLayout;
        properties = new QComboBox(&owner);
        properties->setAccessibleName("Animated property");
        properties->setMinimumContentsLength(12);
        properties->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        modes = new QComboBox(&owner);
        modes->setAccessibleName("Graph mode");
        modes->addItems({"Value Graph", "Speed Graph"});
        components = new QComboBox(&owner);
        components->setAccessibleName("Value component");
        peak = new QLabel(&owner);
        peak->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        peak->setStyleSheet("color: #ffd390");
        toolbar->addWidget(properties);
        toolbar->addWidget(modes);
        toolbar->addWidget(components);
        toolbar->addStretch();
        toolbar->addWidget(peak);
        layout->addLayout(toolbar);

        plot = new CurvePlot(&owner);
        plot->setObjectName("LunarCurvePlot");
        plot->setAccessibleName("Animation curve");
        plot->setMinimumHeight(115);
        plot->setFocusPolicy(Qt::StrongFocus);
        layout->addWidget(plot, 1);

        auto* presets = new QHBoxLayout;
        presets->setSpacing(5);
        struct Preset { const char* name; BezierTiming timing; };
        constexpr std::array builtins{
            Preset{"Linear", {}},
            Preset{"Easy Ease", easyEase},
            Preset{"Accelerate", {.55, 0, .85, .65}},
            Preset{"Decelerate", {.15, .35, .45, 1}},
            Preset{"Overshoot", {.28, .10, .65, 1.6}},
        };
        for (const auto& preset : builtins) {
            auto* card = new QPushButton(curveIcon(preset.timing), preset.name, &owner);
            card->setProperty("graphPreset", true);
            card->setIconSize({36, 23});
            card->setMinimumHeight(29);
            card->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
            card->setToolTip(QString("Apply %1 to the selected segment").arg(preset.name));
            cards.push_back(card);
            presets->addWidget(card, 1);
            QObject::connect(card, &QPushButton::clicked, &owner, [this, timing = preset.timing] {
                setControls(timing);
                applyPreset(timing);
            });
        }
        layout->addLayout(presets);

        auto* custom = new QHBoxLayout;
        custom->setSpacing(5);
        constexpr std::array labels{"X1", "Y1", "X2", "Y2"};
        for (std::size_t i = 0; i < controls.size(); ++i) {
            const bool isX = i % 2 == 0;
            auto* field = new ScrubbableNumberEdit(&owner);
            field->setAccessibleName(QString("Cubic %1").arg(labels[i]));
            field->setDecimals(4);
            field->setRange(isX ? (i == 0 ? .01 : 0) : -10000,
                            isX ? (i == 0 ? 1 : .99) : 10000);
            field->setUnitsPerPixel(isX ? .005 : .01);
            field->setSingleStep(.01);
            field->setMinimumWidth(54);
            field->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
            controls[i] = field;
            auto* label = new QLabel(labels[i], &owner);
            label->setBuddy(field);
            custom->addWidget(label);
            custom->addWidget(field, 1);
        }
        auto* save = new QPushButton("Save", &owner);
        save->setToolTip("Save these cubic controls as a reusable preset");
        saved = new QComboBox(&owner);
        saved->setAccessibleName("Saved cubic presets");
        saved->setMinimumContentsLength(6);
        saved->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        saved->addItem("Saved…");
        apply = new QPushButton("Apply", &owner);
        apply->setToolTip("Apply the cubic controls to the selected segment");
        easeButton = new QPushButton("Ease Key", &owner);
        easeButton->setToolTip("Easy Ease the selected key (F9 with graph focus)");
        custom->addWidget(saved);
        custom->addWidget(save);
        custom->addWidget(apply);
        custom->addWidget(easeButton);
        layout->addLayout(custom);
        setControls(easyEase);
        loadPresets();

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
            plot->mode = index == 0 ? GraphMode::Value : GraphMode::Speed;
            updateComponents();
            rebuild();
        });
        QObject::connect(components, &QComboBox::currentIndexChanged, &owner, [this](int index) {
            plot->component = std::size_t(std::max(0, index));
            rebuild();
        });
        QObject::connect(&session, &StudioSession::sceneChanged, &owner, [this] { refresh(); });
        QObject::connect(&session, &StudioSession::selectionChanged, &owner, [this] { refresh(); });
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
            rebuild();
            loadSegmentControls();
        };
        plot->seek = [this](TimeTicks t) { session.seekExact(t); };
        plot->canEase = [this] { return canEaseSelection() && !plot->gesture; };
        plot->ease = [this] { easeKey(); };
        refresh();
    }

    ~Impl()
    {
        plot->gesture = false;
        delete plot;
    }

    const AnimatedProperty* property() const
    {
        const int index = properties->currentIndex();
        return index < 0 ? nullptr : available[std::size_t(index)];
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
            const auto layer = std::ranges::find(snapshot->layers, address.layer, &LayerState::id);
            if (layer != snapshot->layers.end()) {
                plot->locked = layer->locked;
                visitProperties(*layer, [&](const AnimatedProperty& item, const char* name) {
                    if (item.keyframes.empty() || componentCount(item.base_value) == 0)
                        return;
                    QString nameText = QString::fromUtf8(name);
                    if (properties->findText(nameText) >= 0)
                        nameText += QString(" · %1").arg(item.id);
                    properties->addItem(nameText);
                    available.push_back(&item);
                    if (previous.comp == address.comp && previous.layer == address.layer
                        && previous.property == item.id)
                        properties->setCurrentIndex(properties->count() - 1);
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
            plot->selectedSegment = 0;
            plot->component = 0;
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
        if (!plot->selectedKey)
            return canApplySegment(plot->selectedSegment);
        const auto index = *plot->selectedKey;
        return (index > 0 && canApplySegment(index - 1)) || canApplySegment(index);
    }

    void rebuild()
    {
        const auto* current = drag ? &drag->preview : property();
        plot->keys = current ? resolvedKeys(*current) : std::vector<Keyframe>{};
        plot->curves.clear();
        plot->markers.clear();
        plot->playhead = session.playhead();
        const auto& keys = plot->keys;
        if (plot->selectedKey && *plot->selectedKey >= keys.size())
            plot->selectedKey.reset();
        if (keys.size() > 1)
            plot->selectedSegment = std::min(plot->selectedSegment, keys.size() - 2);
        const auto selected = plot->selectedSegment;
        const bool canApply = canApplySegment(selected);
        apply->setEnabled(canApply);
        easeButton->setEnabled(canEaseSelection());
        for (auto* card : cards)
            card->setEnabled(canApply);
        peak->setText(keys.size() > 1 ? QString("Peak %1 u/s").arg(number(graph_peak_speed(keys[selected], keys[selected + 1])))
                                     : QString());
        if (keys.empty()) {
            plot->update();
            return;
        }

        const auto origin = drag ? plot->range.origin : keys.front().time;
        const auto mode = plot->mode;
        const auto component = plot->component;
        double low = std::numeric_limits<double>::infinity();
        double high = -low;
        const auto include = [&](double value) {
            low = std::min(low, value);
            high = std::max(high, value);
        };
        if (mode == GraphMode::Speed)
            include(0);
        for (std::size_t i = 0; i < keys.size(); ++i) {
            if (mode == GraphMode::Value || keys.size() == 1) {
                const double y = mode == GraphMode::Value ? channel(keys[i].value, component) : 0;
                const QPointF point(tickOffset(keys[i].time, origin), y);
                plot->markers.push_back({i, i == 0 ? 0 : i - 1, {}, point, point});
                include(y);
            }
            if (i + 1 == keys.size())
                break;
            const auto& from = keys[i];
            const auto& to = keys[i + 1];
            const double start = tickOffset(from.time, origin);
            const double span = tickOffset(to.time, from.time);
            auto& points = plot->curves.emplace_back();
            const double visibleSpan = drag ? plot->range.ticks : tickOffset(keys.back().time, origin);
            const auto estimate = span / std::max(1.0, visibleSpan) * plot->chart().width() / 2;
            const int samples = static_cast<int>(std::clamp(estimate, 12.0, 144.0));
            for (int sample = 0; sample <= samples; ++sample) {
                const double t = double(sample) / samples;
                if (const auto y = graph_ordinate(from, to, mode, component, t); y && std::isfinite(*y)) {
                    if (sample == samples && mode == GraphMode::Value
                        && (from.out_interp == InterpMode::Hold || to.in_interp == InterpMode::Hold)
                        && !points.empty())
                        points.emplace_back(start + span, points.back().y());
                    points.emplace_back(start + span * t, *y);
                    include(*y);
                }
            }
            if (mode == GraphMode::Speed && !points.empty()) {
                const double left = graph_ordinate(from, to, mode, component, 0).value_or(0);
                const double right = graph_ordinate(from, to, mode, component, 1).value_or(0);
                const QPointF a(start, left);
                const QPointF b(start + span, right);
                plot->markers.push_back({i, i, {}, a, a});
                plot->markers.push_back({i + 1, i, {}, b, b});
            }
            if (i != selected)
                continue;
            for (const auto side : {GraphSide::Outgoing, GraphSide::Incoming}) {
                const auto handle = graph_handle(from, to, side, mode, component);
                if (!handle || !graph_tangent(from, to, side, mode, component, *handle))
                    continue;
                const bool outgoing = side == GraphSide::Outgoing;
                const auto& endpoint = outgoing ? from : to;
                const double anchorValue = mode == GraphMode::Value ? channel(endpoint.value, component)
                    : graph_ordinate(from, to, mode, component, outgoing ? 0 : 1).value_or(0);
                const QPointF handlePoint(start + handle->position * span, handle->ordinate);
                const QPointF anchor(tickOffset(endpoint.time, origin), anchorValue);
                plot->markers.push_back({i + (outgoing ? 0 : 1), i, side, handlePoint, anchor});
                include(handle->ordinate);
            }
        }
        if (!drag) {
            if (!std::isfinite(low) || !std::isfinite(high)) {
                low = 0;
                high = 1;
            }
            const double scale = std::max({1.0, std::abs(low), std::abs(high)});
            const double pad = high == low ? scale * .05 : (high - low) * .13;
            plot->range = {origin, std::max(1.0, tickOffset(keys.back().time, origin)), low - pad, high + pad};
            if (keys.size() == 1)
                plot->range.ticks = kTicksPerSecond;
        }
        plot->update();
    }

    void beginDrag(const PlotMarker& marker, QPointF start)
    {
        const auto original = *property();
        const auto previousSegment = plot->selectedSegment;
        plot->selectedKey = marker.key;
        // Keep the active segment when either of its two Value keys is selected.
        if (marker.side || plot->mode == GraphMode::Speed
            || (marker.key != plot->selectedSegment && marker.key != plot->selectedSegment + 1))
            plot->selectedSegment = marker.segment;
        const auto origin = plot->toScreen(marker.point);
        const auto time = plot->keys[marker.key].time;
        if (plot->gesture)
            drag = Drag{marker, start, origin, original};
        session.seekExact(time);
        rebuild();
        if (previousSegment != plot->selectedSegment)
            loadSegmentControls();
    }

    void updateDrag(QPointF position)
    {
        if (!drag || !property() || plot->chart().width() <= 0 || plot->chart().height() <= 0)
            return;
        const auto delta = position - drag->start;
        if (std::hypot(delta.x(), delta.y()) < 2 && drag->preview == *property())
            return;
        auto edited = *property();
        const auto& marker = drag->marker;
        auto& key = edited.keyframes[marker.key];
        const auto point = plot->fromScreen(drag->origin + delta);
        if (marker.side) {
            const auto keys = resolvedKeys(edited);
            const auto& from = keys[marker.segment];
            const auto& to = keys[marker.segment + 1];
            const auto start = tickOffset(from.time, plot->range.origin);
            const auto span = tickOffset(to.time, from.time);
            if (span > 0) {
                const auto tangent = graph_tangent(from, to, *marker.side, plot->mode, plot->component,
                                                   {(point.x() - start) / span, point.y()});
                if (tangent) {
                    if (*marker.side == GraphSide::Outgoing) {
                        key.out_interp = InterpMode::Bezier;
                        key.out_tangent = *tangent;
                    } else {
                        key.in_interp = InterpMode::Bezier;
                        key.in_tangent = *tangent;
                    }
                }
            }
        } else {
            if (plot->mode == GraphMode::Value && delta.y() != 0 && std::isfinite(point.y()))
                setChannel(key.value, plot->component, point.y());
            const auto count = edited.keyframes.size();
            const bool roving = count > 2 && marker.key > 0 && marker.key + 1 < count
                && key.roving && (componentCount(key.value) == 2 || componentCount(key.value) == 3);
            if (!roving && delta.x() != 0) {
                const auto minimum = marker.key > 0 ? edited.keyframes[marker.key - 1].time + 1
                                                     : std::min(TimeTicks{0}, key.time);
                const auto maximum = marker.key + 1 < count ? edited.keyframes[marker.key + 1].time - 1
                                                               : std::max(snapshot->duration, key.time);
                // Derive an integer delta from screen movement, preserving the exact stored tick.
                const double ticks = std::round(delta.x() / plot->chart().width() * plot->range.ticks);
                if (ticks <= tickOffset(minimum, key.time))
                    key.time = minimum;
                else if (ticks >= tickOffset(maximum, key.time))
                    key.time = maximum;
                else if (ticks >= -0x1p63 && ticks < 0x1p63)
                    key.time += static_cast<TimeTicks>(ticks);
            }
        }
        drag->preview = std::move(edited);
        rebuild();
    }

    void endDrag(bool accepted)
    {
        if (!drag)
            return;
        auto result = std::move(drag->preview);
        const auto index = drag->marker.key;
        drag.reset();
        const auto seekTime = resolvedKeys(result)[index].time;
        if (accepted && commit(std::move(result))) {
            session.seekExact(seekTime);
            loadSegmentControls();
        } else {
            rebuild();
        }
    }

    bool commit(AnimatedProperty edited)
    {
        const auto* before = property();
        if (!before || *before == edited || plot->locked)
            return false;
        session.execute(std::make_unique<EditGraphProperty>(address, *before, std::move(edited)));
        return true;
    }

    void applyPreset(BezierTiming timing)
    {
        const auto i = plot->selectedSegment;
        if (!canApplySegment(i))
            return;
        auto edited = *property();
        auto keys = resolvedKeys(edited);
        if (!apply_graph_preset(keys[i], keys[i + 1], timing))
            return;
        edited.keyframes[i].out_tangent = keys[i].out_tangent;
        edited.keyframes[i].out_interp = keys[i].out_interp;
        edited.keyframes[i + 1].in_tangent = keys[i + 1].in_tangent;
        edited.keyframes[i + 1].in_interp = keys[i + 1].in_interp;
        commit(std::move(edited));
    }

    void easeKey()
    {
        if (!canEaseSelection())
            return;
        if (!plot->selectedKey) {
            applyPreset(easyEase);
            return;
        }
        auto edited = *property();
        const auto keys = resolvedKeys(edited);
        const auto index = *plot->selectedKey;
        auto& target = edited.keyframes[index];
        if (index > 0) {
            auto from = keys[index - 1];
            auto to = keys[index];
            if (apply_graph_preset(from, to, easyEase)) {
                target.in_interp = to.in_interp;
                target.in_tangent = to.in_tangent;
            }
        }
        if (index + 1 < keys.size()) {
            auto from = keys[index];
            auto to = keys[index + 1];
            if (apply_graph_preset(from, to, easyEase)) {
                target.out_interp = from.out_interp;
                target.out_tangent = from.out_tangent;
            }
        }
        if (commit(std::move(edited)))
            loadSegmentControls();
    }

    void loadSegmentControls()
    {
        const auto i = plot->selectedSegment;
        if (i + 1 < plot->keys.size()) {
            const auto timing = make_segment_timing(plot->keys[i], plot->keys[i + 1]);
            if (!timing.hold)
                setControls(timing.timing);
        }
    }

    BezierTiming readControls() const
    {
        for (auto* field : controls)
            field->interpretText();
        return {controls[0]->value(), controls[1]->value(), controls[2]->value(), controls[3]->value()};
    }

    void setControls(BezierTiming timing)
    {
        controls[0]->setValue(timing.x1);
        controls[1]->setValue(timing.y1);
        controls[2]->setValue(timing.x2);
        controls[3]->setValue(timing.y2);
        saved->setCurrentIndex(0);
    }

    void loadPresets()
    {
        QSettings settings;
        const auto items = settings.value("graph/savedCubics").toList();
        for (const auto& item : items) {
            const auto values = item.toList();
            if (values.size() != 4)
                continue;
            std::array<double, 4> parsed{};
            bool valid = true;
            for (int i = 0; i < 4; ++i) {
                bool ok = false;
                parsed[i] = values[i].toDouble(&ok);
                valid = valid && ok && std::isfinite(parsed[i])
                    && parsed[i] >= controls[i]->minimum() && parsed[i] <= controls[i]->maximum();
            }
            if (valid)
                addSaved({parsed[0], parsed[1], parsed[2], parsed[3]});
        }
    }

    void addSaved(BezierTiming timing)
    {
        const QVariantList values{timing.x1, timing.y1, timing.x2, timing.y2};
        saved->addItem(curveIcon(timing), QString("Curve %1").arg(saved->count()), values);
    }

    void savePreset()
    {
        addSaved(readControls());
        QVariantList items;
        for (int i = 1; i < saved->count(); ++i)
            items.append(saved->itemData(i));
        QSettings settings;
        settings.setValue("graph/savedCubics", items);
        saved->setCurrentIndex(saved->count() - 1);
    }
};

GraphEditorWidget::GraphEditorWidget(StudioSession& session, QWidget* parent)
    : QWidget(parent), impl_(std::make_unique<Impl>(*this, session))
{
}

GraphEditorWidget::~GraphEditorWidget() = default;
