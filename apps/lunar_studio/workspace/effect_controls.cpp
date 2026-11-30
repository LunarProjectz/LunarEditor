#include "effect_controls.hpp"
#include "session.hpp"
#include "../ui/icons.hpp"
#include "../ui/tokens.hpp"
#include "../widgets/scrubbable_number_edit.hpp"
#include "lunar/core/evaluator.hpp"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QDropEvent>
#include <QFile>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>

namespace {

using namespace lunar;
using namespace lunar::ui;

class EffectEdit final : public ICommand {
public:
    EffectEdit(EntityId comp, EntityId layer, EntityId merge, LayerState before, LayerState after)
        : comp_(comp), layer_(layer), merge_(merge), before_(std::move(before)), after_(std::move(after)) {}

    void apply(ProjectState& project) override { assign(project, after_); }
    void revert(ProjectState& project) override { assign(project, before_); }

    bool try_merge(const ICommand& next) noexcept override
    {
        const auto* edit = dynamic_cast<const EffectEdit*>(&next);
        if (edit == nullptr || !is_valid_entity_id(merge_) || edit->merge_ != merge_
            || edit->comp_ != comp_ || edit->layer_ != layer_)
            return false;
        after_ = std::move(edit->after_);
        return true;
    }

private:
    void assign(ProjectState& project, const LayerState& value) const
    {
        const auto comp = std::ranges::find(project.comps, comp_, &CompState::id);
        if (comp == project.comps.end())
            return;
        const auto layer = std::ranges::find(comp->layers, layer_, &LayerState::id);
        if (layer != comp->layers.end())
            *layer = value;
    }

    EntityId comp_;
    EntityId layer_;
    EntityId merge_;
    LayerState before_;
    mutable LayerState after_;
};

// Compact 18x18 AE Angle Dial control
class AngleDial final : public QWidget {
public:
    explicit AngleDial(QWidget* parent = nullptr) : QWidget(parent)
    {
        setFixedSize(18, 18);
        setCursor(Qt::PointingHandCursor);
    }

    void setAngle(double degrees)
    {
        angle_ = degrees;
        update();
    }

    std::function<void(double)> onChanged;

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QPointF c(width() * 0.5, height() * 0.5);
        const double r = 7.0;
        p.setPen(QPen(kBorderControl, 1.2));
        p.setBrush(kBgInput);
        p.drawEllipse(c, r, r);
        const double rad = (angle_ - 90.0) * (3.14159265358979323846 / 180.0);
        p.setPen(QPen(kAccentBlue, 1.5));
        p.drawLine(c, QPointF(c.x() + std::cos(rad) * (r - 1.0), c.y() + std::sin(rad) * (r - 1.0)));
    }

    void mousePressEvent(QMouseEvent* event) override { updateFromPoint(event->position()); }
    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (event->buttons() & Qt::LeftButton)
            updateFromPoint(event->position());
    }

private:
    void updateFromPoint(const QPointF& pt)
    {
        const double dx = pt.x() - width() * 0.5;
        const double dy = pt.y() - height() * 0.5;
        double deg = std::atan2(dy, dx) * (180.0 / 3.14159265358979323846) + 90.0;
        if (deg < 0.0)
            deg += 360.0;
        angle_ = std::round(deg * 10.0) / 10.0;
        update();
        if (onChanged)
            onChanged(angle_);
    }

    double angle_{0.0};
};

// QTreeWidget subclass that supports drag-and-drop reordering of top-level effect groups
class EffectTreeWidget final : public QTreeWidget {
public:
    explicit EffectTreeWidget(QWidget* parent = nullptr) : QTreeWidget(parent)
    {
        setDragEnabled(true);
        setAcceptDrops(true);
        setDropIndicatorShown(true);
        setDragDropMode(QAbstractItemView::InternalMove);
        setDefaultDropAction(Qt::MoveAction);
    }

    std::function<void(int, int)> onEffectReordered;

protected:
    void dropEvent(QDropEvent* event) override
    {
        auto* dragged = currentItem();
        if (!dragged || dragged->parent() != nullptr) {
            event->ignore();
            return;
        }
        const int fromIdx = indexOfTopLevelItem(dragged);
        auto* target = itemAt(event->position().toPoint());
        while (target && target->parent() != nullptr)
            target = target->parent();
        int toIdx = target ? indexOfTopLevelItem(target) : topLevelItemCount() - 1;
        if (fromIdx >= 0 && toIdx >= 0 && fromIdx != toIdx && onEffectReordered) {
            event->acceptProposedAction();
            onEffectReordered(fromIdx, toIdx);
            return;
        }
        event->ignore();
    }
};

QHash<QString, QJsonObject> loadDescriptors()
{
    QHash<QString, QJsonObject> result;
    const QDir directory(":/effects");
    for (const auto& name : directory.entryList({"*.meta.json"}, QDir::Files)) {
        QFile file(directory.filePath(name));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const auto descriptor = QJsonDocument::fromJson(file.readAll()).object();
        result.insert(descriptor.value("id").toString(), descriptor);
    }
    return result;
}

std::optional<PropValue> defaultValue(const PropValue& current, const QJsonObject& descriptor)
{
    const auto value = descriptor.value("default");
    if (descriptor.value("type") == "enum" && std::holds_alternative<double>(current)) {
        const auto options = descriptor.value("options").toArray();
        for (qsizetype i = 0; i < options.size(); ++i)
            if (options[i] == value)
                return static_cast<double>(i);
    }
    if (std::holds_alternative<CurveLUT>(current) && value == "identity")
        return CurveLUT{};
    if (std::holds_alternative<double>(current) && value.isDouble())
        return value.toDouble();
    if (std::holds_alternative<bool>(current) && value.isBool())
        return value.toBool();
    const auto color = value.toArray();
    if (std::holds_alternative<glm::dvec3>(current) && color.size() >= 3)
        return glm::dvec3(color[0].toDouble(), color[1].toDouble(), color[2].toDouble());
    return {};
}

class EffectControls final : public QWidget {
public:
    explicit EffectControls(StudioSession& session) : session_(session)
    {
        setObjectName("effect-controls-panel");
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);

        // Seamless #323232 AE Effect Controls header strip
        auto* headerBar = new QWidget(this);
        headerBar->setFixedHeight(22);
        headerBar->setStyleSheet("background: #323232; border-bottom: 1px solid #252525;");
        auto* hLayout = new QHBoxLayout(headerBar);
        hLayout->setContentsMargins(8, 0, 8, 0);
        heading_ = new QLabel(headerBar);
        heading_->setProperty("role", "heading");
        auto* fxCount = new QLabel(headerBar);
        fxCount->setProperty("role", "muted");
        fxCount_ = fxCount;
        hLayout->addWidget(heading_, 1);
        hLayout->addWidget(fxCount);
        layout->addWidget(headerBar);

        tree_ = new EffectTreeWidget(this);
        tree_->setObjectName("effect-controls-tree");
        tree_->setAccessibleName("Selected layer effect parameters");
        tree_->setHeaderLabels({"Parameter", "Value"});
        tree_->setIndentation(12);
        tree_->setAlternatingRowColors(true);
        tree_->setContextMenuPolicy(Qt::CustomContextMenu);
        tree_->header()->setSectionResizeMode(0, QHeaderView::Interactive);
        tree_->header()->setSectionResizeMode(1, QHeaderView::Stretch);
        tree_->header()->resizeSection(0, 128);
        tree_->onEffectReordered = [this](int from, int to) { reorderEffect(from, to); };
        layout->addWidget(tree_, 1);

        connect(tree_, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pt) {
            auto* item = tree_->itemAt(pt);
            if (!item)
                return;
            while (item->parent())
                item = item->parent();
            const int idx = tree_->indexOfTopLevelItem(item);
            if (idx < 0)
                return;
            QMenu menu(tree_);
            auto* moveUp = menu.addAction("Move Effect Up");
            moveUp->setEnabled(idx > 0);
            connect(moveUp, &QAction::triggered, this, [this, idx] { reorderEffect(idx, idx - 1); });
            auto* moveDown = menu.addAction("Move Effect Down");
            moveDown->setEnabled(idx + 1 < tree_->topLevelItemCount());
            connect(moveDown, &QAction::triggered, this, [this, idx] { reorderEffect(idx, idx + 1); });
            menu.addSeparator();
            connect(menu.addAction("Delete Effect"), &QAction::triggered, this, [this, idx] { removeEffect(idx); });
            menu.exec(tree_->viewport()->mapToGlobal(pt));
        });

        connect(&session_, &StudioSession::sceneChanged, this, [this] { refresh(); });
        connect(&session_, &StudioSession::selectionChanged, this, [this] { refresh(); });
        connect(&session_, &StudioSession::timeChanged, this, [this] { refresh(); });
        refresh();
    }

private:
    void reorderEffect(int fromIdx, int toIdx)
    {
        const auto comp = session_.snapshot();
        if (!comp)
            return;
        const auto layer = std::ranges::find(comp->layers, session_.selectedLayer(), &LayerState::id);
        if (layer == comp->layers.end() || layer->locked)
            return;
        if (fromIdx < 0 || toIdx < 0 || fromIdx == toIdx
            || fromIdx >= static_cast<int>(layer->effects.size())
            || toIdx >= static_cast<int>(layer->effects.size()))
            return;
        auto after = *layer;
        auto moved = std::move(after.effects[static_cast<std::size_t>(fromIdx)]);
        after.effects.erase(after.effects.begin() + fromIdx);
        after.effects.insert(after.effects.begin() + toIdx, std::move(moved));
        session_.execute(std::make_unique<EffectEdit>(comp->id, layer->id, kInvalidEntityId, *layer, std::move(after)));
    }

    void removeEffect(int idx)
    {
        const auto comp = session_.snapshot();
        if (!comp)
            return;
        const auto layer = std::ranges::find(comp->layers, session_.selectedLayer(), &LayerState::id);
        if (layer == comp->layers.end() || layer->locked
            || idx < 0 || idx >= static_cast<int>(layer->effects.size()))
            return;
        auto after = *layer;
        after.effects.erase(after.effects.begin() + idx);
        session_.execute(std::make_unique<EffectEdit>(comp->id, layer->id, kInvalidEntityId, *layer, std::move(after)));
    }

    void edit(EntityId layerId, EntityId effectId, EntityId merge,
              const std::function<void(LayerState&, EffectInstance&)>& mutate)
    {
        const auto comp = session_.snapshot();
        if (!comp || session_.selectedLayer() != layerId)
            return;
        const auto layer = std::ranges::find(comp->layers, layerId, &LayerState::id);
        if (layer == comp->layers.end() || layer->locked)
            return;
        auto after = *layer;
        auto effect = std::ranges::find(after.effects, effectId, &EffectInstance::id);
        if (effect == after.effects.end())
            return;
        mutate(after, *effect);
        if (after != *layer)
            session_.execute(std::make_unique<EffectEdit>(comp->id, layerId, merge, *layer, std::move(after)));
    }

    void setParameter(EntityId layer, EntityId effect, EntityId parameter, PropValue value)
    {
        const auto time = session_.playhead();
        edit(layer, effect, parameter, [parameter, time, &value](LayerState&, EffectInstance& target) {
            const auto property = std::ranges::find(target.parameters, parameter, &AnimatedProperty::id);
            if (property == target.parameters.end())
                return;
            if (property->keyframes.empty()) {
                property->base_value = value;
                return;
            }
            auto& keys = property->keyframes;
            const auto key = std::ranges::lower_bound(keys, time, {}, &Keyframe::time);
            if (key != keys.end() && key->time == time)
                key->value = value;
            else
                keys.insert(key, Keyframe{time, value});
        });
    }

    using Refresh = std::function<void(const AnimatedProperty&, TimeTicks, bool)>;

    void addParameter(QTreeWidgetItem* group, const LayerState& layer, const EffectInstance& effect,
                      const AnimatedProperty& property, const QJsonObject& descriptor)
    {
        auto title = descriptor.value("label").toString(QString::fromStdString(property.match_name));
        auto* row = new QTreeWidgetItem(group, {title});
        row->setFlags(row->flags() & ~Qt::ItemIsDragEnabled & ~Qt::ItemIsDropEnabled);

        auto* strip = new QWidget(tree_);
        strip->setStyleSheet("background: transparent;");
        auto* layout = new QHBoxLayout(strip);
        layout->setContentsMargins(2, 1, 4, 1);
        layout->setSpacing(4);

        // Stopwatch icon toggles keyframing / animation on parameter
        auto* watch = new QToolButton(strip);
        watch->setObjectName("effect-param-stopwatch");
        watch->setProperty("aeFlat", true);
        watch->setToolTip("Toggle keyframing (Stopwatch)");
        watch->setAccessibleName(title + " stopwatch");
        watch->setIcon(makeIcon(IconId::Stopwatch, 12));
        watch->setIconSize(QSize(12, 12));
        watch->setCheckable(true);
        watch->setFixedSize(16, 16);
        layout->addWidget(watch);

        // Keyframe diamond button at current playhead
        auto* key = new QToolButton(strip);
        key->setProperty("aeFlat", true);
        key->setText(QStringLiteral("\u25c7"));
        key->setCheckable(true);
        key->setAccessibleName(title + " keyframe");
        key->setToolTip("Add or remove keyframe at current time");
        key->setFixedSize(16, 16);
        layout->addWidget(key);

        const auto set = [this, l = layer.id, e = effect.id, p = property.id](PropValue value) {
            setParameter(l, e, p, std::move(value));
        };

        Refresh updateEditor;
        if (std::holds_alternative<double>(property.base_value) && descriptor.value("type") == "enum") {
            auto* field = new QComboBox(strip);
            field->setProperty("aeFlat", true);
            field->setAccessibleName(title);
            field->setFixedHeight(17);
            for (const auto option : descriptor.value("options").toArray())
                field->addItem(option.toString());
            layout->addWidget(field, 1);
            connect(field, &QComboBox::activated, strip, [set](int index) {
                if (index >= 0)
                    set(static_cast<double>(index));
            });
            updateEditor = [field](const AnimatedProperty& param, TimeTicks time, bool enabled) {
                const QSignalBlocker blocker(field);
                field->setEnabled(enabled);
                const double value = std::get<double>(evaluate_property_value_only(param, time));
                field->setCurrentIndex(value >= 0 && value < field->count() ? static_cast<int>(value) : -1);
            };
        } else if (std::holds_alternative<double>(property.base_value)) {
            const bool hasMin = descriptor.contains("min") && descriptor.value("min").isDouble();
            const bool hasMax = descriptor.contains("max") && descriptor.value("max").isDouble();
            const double minV = descriptor.value("min").toDouble(-1.0e9);
            const double maxV = descriptor.value("max").toDouble(1.0e9);
            const bool isAngle = title.contains("angle", Qt::CaseInsensitive)
                || title.contains("rotation", Qt::CaseInsensitive)
                || title.contains("direction", Qt::CaseInsensitive);

            AngleDial* dial = nullptr;
            if (isAngle) {
                dial = new AngleDial(strip);
                dial->onChanged = [set](double deg) { set(deg); };
                layout->addWidget(dial);
            }

            // Borderless AE blue scrubbable numeric field (inherits theme.cpp QDoubleSpinBox rule)
            auto* field = new ScrubbableNumberEdit(strip);
            field->setAccessibleName(title);
            field->setDecimals(2);
            field->setRange(minV, maxV);
            field->setSingleStep(descriptor.value("step").toDouble(0.1));
            field->setUnitsPerPixel(field->singleStep());
            field->setMinimumWidth(50);
            field->setFixedHeight(17);
            layout->addWidget(field);

            QSlider* slider = nullptr;
            if (hasMin && hasMax && (maxV - minV) > 0.0 && (maxV - minV) <= 10000.0) {
                slider = new QSlider(Qt::Horizontal, strip);
                slider->setRange(0, 1000);
                slider->setFixedHeight(14);
                layout->addWidget(slider, 1);
                connect(slider, &QSlider::valueChanged, strip, [set, minV, maxV](int sv) {
                    const double v = minV + (static_cast<double>(sv) / 1000.0) * (maxV - minV);
                    set(v);
                });
            } else {
                layout->addStretch(1);
            }

            connect(field, &QDoubleSpinBox::valueChanged, strip, [set](double value) { set(value); });
            updateEditor = [field, slider, dial, minV, maxV](const AnimatedProperty& param, TimeTicks time, bool enabled) {
                const double val = std::get<double>(evaluate_property_value_only(param, time));
                {
                    const QSignalBlocker blocker(field);
                    field->setEnabled(enabled);
                    auto* input = field->findChild<QLineEdit*>();
                    if (!input || !input->hasFocus() || !input->isModified())
                        field->setValue(val);
                }
                if (slider) {
                    const QSignalBlocker blocker(slider);
                    slider->setEnabled(enabled);
                    const double frac = std::clamp((val - minV) / std::max(1.0e-6, maxV - minV), 0.0, 1.0);
                    slider->setValue(static_cast<int>(std::llround(frac * 1000.0)));
                }
                if (dial) {
                    dial->setEnabled(enabled);
                    dial->setAngle(val);
                }
            };
        } else if (std::holds_alternative<bool>(property.base_value)) {
            auto* field = new QCheckBox(strip);
            field->setAccessibleName(title);
            layout->addWidget(field, 1);
            connect(field, &QCheckBox::toggled, strip, [set](bool value) { set(value); });
            updateEditor = [field](const AnimatedProperty& param, TimeTicks time, bool enabled) {
                const QSignalBlocker blocker(field);
                field->setEnabled(enabled);
                field->setChecked(std::get<bool>(evaluate_property_value_only(param, time)));
            };
        } else if (std::holds_alternative<glm::dvec3>(property.base_value)) {
            auto* field = new QToolButton(strip);
            field->setAccessibleName(title);
            field->setFixedHeight(17);
            layout->addWidget(field, 1);
            connect(field, &QToolButton::clicked, strip, [field, set] {
                const auto color = QColorDialog::getColor(field->property("swatch").value<QColor>(), field);
                if (color.isValid())
                    set(glm::dvec3(color.redF(), color.greenF(), color.blueF()));
            });
            updateEditor = [field](const AnimatedProperty& param, TimeTicks time, bool enabled) {
                const auto rgb = std::get<glm::dvec3>(evaluate_property_value_only(param, time));
                const auto color = QColor::fromRgbF(std::clamp(rgb.x, 0.0, 1.0),
                                                    std::clamp(rgb.y, 0.0, 1.0),
                                                    std::clamp(rgb.z, 0.0, 1.0));
                const QColor textCol = color.lightness() > 140 ? QColor("#151515") : QColor("#f2f2f2");
                field->setText(color.name().toUpper());
                field->setStyleSheet(QString("QToolButton { background: %1; color: %2; border: 1px solid #4d4d4d; padding: 0 6px; }")
                                         .arg(color.name(), textCol.name()));
                field->setProperty("swatch", color);
                field->setEnabled(enabled);
            };
        } else {
            watch->hide();
            key->hide();
            auto* lbl = new QLabel(tr("Curve LUT (use Graph/Curve)"), strip);
            lbl->setProperty("role", "muted");
            layout->addWidget(lbl, 1);
        }

        connect(watch, &QToolButton::clicked, strip, [this, l = layer.id, e = effect.id, p = property.id] {
            const auto time = session_.playhead();
            edit(l, e, {}, [p, time](LayerState&, EffectInstance& target) {
                const auto prop = std::ranges::find(target.parameters, p, &AnimatedProperty::id);
                if (prop == target.parameters.end())
                    return;
                if (prop->keyframes.empty()) {
                    prop->keyframes.push_back(Keyframe{time, evaluate_property_value_only(*prop, time)});
                } else {
                    prop->base_value = evaluate_property_value_only(*prop, time);
                    prop->keyframes.clear();
                }
            });
        });

        connect(key, &QToolButton::clicked, strip, [this, l = layer.id, e = effect.id, p = property.id] {
            const auto time = session_.playhead();
            edit(l, e, {}, [p, time](LayerState&, EffectInstance& target) {
                const auto prop = std::ranges::find(target.parameters, p, &AnimatedProperty::id);
                if (prop == target.parameters.end())
                    return;
                auto& keys = prop->keyframes;
                const auto at = std::ranges::lower_bound(keys, time, {}, &Keyframe::time);
                if (at != keys.end() && at->time == time) {
                    if (keys.size() == 1)
                        prop->base_value = at->value;
                    keys.erase(at);
                } else {
                    const auto value = evaluate_property_value_only(*prop, time);
                    keys.insert(at, Keyframe{time, value});
                }
            });
        });

        tree_->setItemWidget(row, 1, strip);
        parameters_.push_back([watch, key, updateEditor, id = property.id, effectId = effect.id](
                                  const LayerState& current, TimeTicks time) {
            const auto e = std::ranges::find(current.effects, effectId, &EffectInstance::id);
            if (e == current.effects.end())
                return;
            const auto p = std::ranges::find(e->parameters, id, &AnimatedProperty::id);
            if (p == e->parameters.end())
                return;
            const bool enabled = !current.locked;
            watch->setEnabled(enabled);
            key->setEnabled(enabled);
            const bool animated = !p->keyframes.empty();
            {
                const QSignalBlocker bw(watch);
                watch->setChecked(animated);
                watch->setIcon(makeIcon(IconId::Stopwatch, 12, animated ? kAccentBlue : kTextMuted, kAccentBlue));
            }
            const auto at = std::ranges::lower_bound(p->keyframes, time, {}, &Keyframe::time);
            const bool onKey = (at != p->keyframes.end() && at->time == time);
            {
                const QSignalBlocker bk(key);
                key->setChecked(onKey);
                key->setText(onKey ? QStringLiteral("\u25c6") : QStringLiteral("\u25c7"));
            }
            if (updateEditor)
                updateEditor(*p, time, enabled);
        });
    }

    void rebuild(const LayerState* layer)
    {
        parameters_.clear();
        groups_.clear();
        tree_->clear();
        if (layer == nullptr)
            return;
        for (const auto& effect : layer->effects) {
            const auto descriptor = descriptors_.value(QString::fromStdString(effect.match_name));
            const auto fields = descriptor.value("parameters").toArray();
            auto* group = new QTreeWidgetItem(tree_, {QString::fromStdString(effect.name)});
            group->setIcon(0, makeIcon(IconId::Fx, 12, effect.enabled ? kAccentBlue : kTextMuted));
            group->setFlags((group->flags() | Qt::ItemIsDragEnabled) & ~Qt::ItemIsDropEnabled);
            group->setBackground(0, QColor("#2d2d2d"));
            group->setBackground(1, QColor("#2d2d2d"));

            auto* strip = new QWidget(tree_);
            strip->setStyleSheet("background: transparent;");
            auto* layout = new QHBoxLayout(strip);
            layout->setContentsMargins(2, 1, 4, 1);
            layout->setSpacing(6);

            auto* toggle = new QCheckBox(tr("fx"), strip);
            toggle->setAccessibleName(QString::fromStdString(effect.name) + " enabled");
            layout->addWidget(toggle);
            connect(toggle, &QCheckBox::toggled, strip, [this, l = layer->id, e = effect.id](bool checked) {
                edit(l, e, {}, [checked](LayerState&, EffectInstance& target) { target.enabled = checked; });
            });

            layout->addStretch(1);

            auto* reset = new QToolButton(strip);
            reset->setProperty("aeLink", true);
            reset->setText(tr("Reset"));
            reset->setEnabled(!fields.isEmpty() && !layer->locked);
            layout->addWidget(reset);
            connect(reset, &QToolButton::clicked, strip, [this, l = layer->id, e = effect.id, fields] {
                edit(l, e, {}, [&fields](LayerState&, EffectInstance& target) {
                    for (auto& property : target.parameters) {
                        for (const auto field : fields) {
                            const auto metadata = field.toObject();
                            if (metadata.value("name").toString().toStdString() != property.match_name)
                                continue;
                            if (auto resetValue = defaultValue(property.base_value, metadata)) {
                                property.base_value = *resetValue;
                                property.keyframes.clear();
                            }
                            break;
                        }
                    }
                });
            });

            tree_->setItemWidget(group, 1, strip);
            for (const auto& property : effect.parameters) {
                QJsonObject metadata;
                for (const auto field : fields) {
                    if (field.toObject().value("name").toString().toStdString() == property.match_name) {
                        metadata = field.toObject();
                        break;
                    }
                }
                addParameter(group, *layer, effect, property, metadata);
            }
            group->setExpanded(true);
            groups_.push_back(toggle);
        }
    }

    void refresh()
    {
        const auto comp = session_.snapshot();
        const LayerState* selected = nullptr;
        if (comp) {
            const auto found = std::ranges::find(comp->layers, session_.selectedLayer(), &LayerState::id);
            if (found != comp->layers.end())
                selected = &*found;
        }
        if (selected && comp) {
            heading_->setText(QString("%1  \u2022  %2")
                                  .arg(QString::fromStdString(comp->name), QString::fromStdString(selected->name)));
            fxCount_->setText(QString("%1 fx").arg(selected->effects.size()));
        } else {
            heading_->setText(tr("No layer selected"));
            fxCount_->clear();
        }

        std::vector<EntityId> structure;
        if (selected) {
            structure.push_back(selected->id);
            for (const auto& effect : selected->effects) {
                structure.push_back(effect.id);
                for (const auto& parameter : effect.parameters)
                    structure.push_back(parameter.id);
            }
        }
        if (structure != structure_) {
            structure_ = std::move(structure);
            rebuild(selected);
        }
        if (selected) {
            for (std::size_t i = 0; i < groups_.size() && i < selected->effects.size(); ++i) {
                const QSignalBlocker blocker(groups_[i]);
                groups_[i]->setEnabled(!selected->locked);
                groups_[i]->setChecked(selected->effects[i].enabled);
            }
            for (const auto& update : parameters_)
                update(*selected, session_.playhead());
        }
    }

    StudioSession& session_;
    const QHash<QString, QJsonObject> descriptors_ = loadDescriptors();
    QLabel* heading_{};
    QLabel* fxCount_{};
    EffectTreeWidget* tree_{};
    std::vector<EntityId> structure_;
    std::vector<QCheckBox*> groups_;
    std::vector<std::function<void(const LayerState&, TimeTicks)>> parameters_;
};

} // namespace

QWidget* makeEffectControls(StudioSession& session)
{
    return new EffectControls(session);
}

bool applyStudioEffect(StudioSession& session, const QString& effectId)
{
    static const auto descriptors = loadDescriptors();
    const auto descriptor = descriptors.value(effectId);
    const auto comp = session.snapshot();
    if (!comp || descriptor.isEmpty())
        return false;
    const auto layer = std::ranges::find(comp->layers, session.selectedLayer(), &LayerState::id);
    if (layer == comp->layers.end() || layer->locked)
        return false;
    EffectInstance effect;
    effect.match_name = effectId.toStdString();
    effect.name = descriptor.value("display_name").toString().toStdString();
    for (const auto field : descriptor.value("parameters").toArray()) {
        const auto metadata = field.toObject();
        const auto type = metadata.value("type").toString();
        const PropValue fallback = type == "bool" ? PropValue(false)
            : type == "color" ? PropValue(glm::dvec3(1))
            : type == "curve" ? PropValue(CurveLUT{}) : PropValue(0.0);
        effect.parameters.push_back(make_animated_property(
            metadata.value("name").toString().toStdString(), defaultValue(fallback, metadata).value_or(fallback)));
    }
    auto after = *layer;
    after.effects_enabled = true;
    after.effects.push_back(std::move(effect));
    session.execute(std::make_unique<EffectEdit>(comp->id, layer->id, kInvalidEntityId, *layer, std::move(after)));
    return true;
}
