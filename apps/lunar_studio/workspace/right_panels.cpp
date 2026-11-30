#include "right_panels.hpp"
#include "effect_controls.hpp"
#include "session.hpp"
#include "../ui/icons.hpp"
#include "../ui/tokens.hpp"
#include "../widgets/scrubbable_number_edit.hpp"
#include "lunar/core/evaluator.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <array>
#include <cmath>

namespace {

using namespace lunar;
using namespace lunar::ui;

class TransformPropEdit final : public ICommand {
public:
    TransformPropEdit(EntityId comp, EntityId layer, EntityId merge, LayerState before, LayerState after)
        : comp_(comp), layer_(layer), merge_(merge), before_(std::move(before)), after_(std::move(after)) {}

    void apply(ProjectState& project) override { assign(project, after_); }
    void revert(ProjectState& project) override { assign(project, before_); }

    bool try_merge(const ICommand& next) noexcept override
    {
        const auto* other = dynamic_cast<const TransformPropEdit*>(&next);
        if (!other || !is_valid_entity_id(merge_) || other->merge_ != merge_
            || other->comp_ != comp_ || other->layer_ != layer_)
            return false;
        after_ = other->after_;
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
    LayerState after_;
};

// Seamless AE 2026 section divider header on #323232 with subtle #262626 hairline
QWidget* makeSectionHeader(const QString& title, QWidget* parent)
{
    auto* bar = new QWidget(parent);
    bar->setFixedHeight(20);
    bar->setStyleSheet("background: #323232; border-top: 1px solid #262626;");
    auto* l = new QHBoxLayout(bar);
    l->setContentsMargins(7, 2, 6, 0);
    auto* lbl = new QLabel("\u25be  " + title, bar);
    lbl->setProperty("role", "heading");
    l->addWidget(lbl);
    l->addStretch(1);
    return bar;
}

// Borderless AE blue/RGB scrubbable numeric field on #323232 (hover/focus reveals subtle edit box)
ScrubbableNumberEdit* makeScrubField(double minV, double maxV, double step, const QString& suffix,
                                     const QColor& textColor, QWidget* parent)
{
    auto* ed = new ScrubbableNumberEdit(parent);
    ed->setDecimals(1);
    ed->setRange(minV, maxV);
    ed->setSingleStep(step);
    ed->setUnitsPerPixel(step);
    ed->setSuffix(suffix);
    ed->setFixedHeight(17);
    ed->setMinimumWidth(46);
    ed->setStyleSheet(QString(
                          "QDoubleSpinBox { color: %1; background: transparent; border: 1px solid transparent; padding: 0 2px; }"
                          "QDoubleSpinBox:hover { background: #282828; border-color: #464646; }"
                          "QDoubleSpinBox:focus { background: #1d1d1d; border-color: #629ef2; color: #ebebeb; }")
                          .arg(textColor.name()));
    return ed;
}

QString formatTC(TimeTicks ticks, RationalFps fps)
{
    const std::int64_t totalFrames = std::max<std::int64_t>(0, frame_from_ticks(ticks, fps));
    const std::int64_t fpsInt = std::max<std::int64_t>(1, static_cast<std::int64_t>(std::llround(fps.value())));
    const std::int64_t ff = totalFrames % fpsInt;
    const std::int64_t totalSec = totalFrames / fpsInt;
    return QString("%1:%2:%3:%4")
        .arg(totalSec / 3600)
        .arg((totalSec / 60) % 60, 2, 10, QLatin1Char('0'))
        .arg(totalSec % 60, 2, 10, QLatin1Char('0'))
        .arg(ff, 2, 10, QLatin1Char('0'));
}

} // namespace

QWidget* makePropertiesPanel(StudioSession& session)
{
    auto* panel = new QWidget;
    panel->setObjectName("properties-panel");
    auto* outer = new QVBoxLayout(panel);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    // Selected layer header strip (seamless #323232)
    auto* header = new QWidget(panel);
    header->setFixedHeight(23);
    header->setStyleSheet("background: #323232; border-bottom: 1px solid #262626;");
    auto* hLayout = new QHBoxLayout(header);
    hLayout->setContentsMargins(8, 0, 8, 0);
    hLayout->setSpacing(6);
    auto* swatch = new QLabel(header);
    swatch->setFixedSize(9, 9);
    auto* layerTitle = new QLabel("No layer selected", header);
    layerTitle->setProperty("role", "heading");
    auto* resetBtn = new QToolButton(header);
    resetBtn->setObjectName("properties-reset-transform");
    resetBtn->setProperty("aeLink", true);
    resetBtn->setText("Reset");
    hLayout->addWidget(swatch);
    hLayout->addWidget(layerTitle, 1);
    hLayout->addWidget(resetBtn);
    outer->addWidget(header);

    auto* scroll = new QScrollArea(panel);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* body = new QWidget;
    auto* bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 6);
    bodyLayout->setSpacing(0);

    bodyLayout->addWidget(makeSectionHeader("Transform", body));

    auto* gridHost = new QWidget(body);
    auto* grid = new QGridLayout(gridHost);
    grid->setContentsMargins(8, 4, 8, 5);
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(2);

    auto* anchorX = makeScrubField(-50000, 50000, 1.0, "", kAccentBlue, gridHost);
    auto* anchorY = makeScrubField(-50000, 50000, 1.0, "", kAccentBlue, gridHost);
    auto* posX = makeScrubField(-50000, 50000, 1.0, "", kAccentBlue, gridHost);
    posX->setObjectName("properties-pos-x");
    auto* posY = makeScrubField(-50000, 50000, 1.0, "", kAccentBlue, gridHost);
    posY->setObjectName("properties-pos-y");
    auto* scaleX = makeScrubField(-10000, 10000, 0.5, "%", kAccentBlue, gridHost);
    auto* scaleY = makeScrubField(-10000, 10000, 0.5, "%", kAccentBlue, gridHost);
    auto* rotZ = makeScrubField(-36000, 36000, 0.5, "\u00b0", kAccentBlue, gridHost);
    auto* opacity = makeScrubField(0.0, 100.0, 0.5, "%", kAccentBlue, gridHost);
    opacity->setObjectName("properties-opacity");

    const auto addPairRow = [grid](int r, const QString& name, QWidget* a, QWidget* b) {
        auto* lbl = new QLabel(name);
        lbl->setProperty("role", "muted");
        grid->addWidget(lbl, r, 0, Qt::AlignRight | Qt::AlignVCenter);
        grid->addWidget(a, r, 1);
        if (b)
            grid->addWidget(b, r, 2);
    };
    addPairRow(0, "Anchor Point", anchorX, anchorY);
    addPairRow(1, "Position", posX, posY);
    addPairRow(2, "Scale", scaleX, scaleY);
    addPairRow(3, "Rotation", rotZ, nullptr);
    addPairRow(4, "Opacity", opacity, nullptr);
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    bodyLayout->addWidget(gridHost);

    // Quick Align inside Properties (matches AE 2026 Properties panel)
    bodyLayout->addWidget(makeSectionHeader("Align", body));
    auto* alignStrip = new QWidget(body);
    auto* aLayout = new QHBoxLayout(alignStrip);
    aLayout->setContentsMargins(8, 3, 8, 4);
    aLayout->setSpacing(3);
    const std::array<std::pair<IconId, StudioSession::AlignOp>, 6> alignButtons{{
        {IconId::AlignLeft, StudioSession::AlignOp::Left},
        {IconId::AlignCenterH, StudioSession::AlignOp::CenterH},
        {IconId::AlignRight, StudioSession::AlignOp::Right},
        {IconId::AlignTop, StudioSession::AlignOp::Top},
        {IconId::AlignCenterV, StudioSession::AlignOp::CenterV},
        {IconId::AlignBottom, StudioSession::AlignOp::Bottom},
    }};
    for (const auto& [iconId, op] : alignButtons) {
        auto* btn = new QToolButton(alignStrip);
        btn->setProperty("aeFlat", true);
        btn->setIcon(makeIcon(iconId, 13, kTextSecondary));
        btn->setIconSize(QSize(13, 13));
        btn->setFixedSize(22, 20);
        QObject::connect(btn, &QToolButton::clicked, &session, [&session, op] { session.alignSelectedLayers(op); });
        aLayout->addWidget(btn);
    }
    aLayout->addStretch(1);
    bodyLayout->addWidget(alignStrip);

    // Blend & Layer Flags section
    bodyLayout->addWidget(makeSectionHeader("Compositing", body));
    auto* compBox = new QWidget(body);
    auto* cGrid = new QGridLayout(compBox);
    cGrid->setContentsMargins(8, 4, 8, 4);
    cGrid->setHorizontalSpacing(6);
    cGrid->setVerticalSpacing(3);
    auto* blendLbl = new QLabel("Blend Mode", compBox);
    blendLbl->setProperty("role", "muted");
    auto* blendCombo = new QComboBox(compBox);
    blendCombo->setProperty("aeFlat", true);
    blendCombo->addItems({"Normal", "Add", "Multiply", "Screen", "Overlay", "Soft Light",
                          "Hard Light", "Difference", "Exclusion", "Color Dodge", "Linear Dodge",
                          "Darken", "Lighten", "Silhouette Alpha", "Stencil Alpha"});
    cGrid->addWidget(blendLbl, 0, 0, Qt::AlignRight);
    cGrid->addWidget(blendCombo, 0, 1);
    cGrid->setColumnStretch(1, 1);
    bodyLayout->addWidget(compBox);
    bodyLayout->addStretch(1);

    scroll->setWidget(body);
    outer->addWidget(scroll, 1);

    const auto setTransform = [&session](EntityId mergeKey, auto mutator) {
        const auto comp = session.snapshot();
        if (!comp)
            return;
        const auto it = std::ranges::find(comp->layers, session.selectedLayer(), &LayerState::id);
        if (it == comp->layers.end() || it->locked)
            return;
        auto after = *it;
        mutator(after, session.playhead());
        if (after != *it)
            session.execute(std::make_unique<TransformPropEdit>(comp->id, it->id, mergeKey, *it, std::move(after)));
    };

    const auto setVecComp = [](AnimatedProperty& prop, TimeTicks t, int idx, double v) {
        auto val = evaluate_property_value_only(prop, t);
        if (!std::holds_alternative<glm::dvec3>(val))
            return;
        auto vec = std::get<glm::dvec3>(val);
        if (idx == 0) vec.x = v;
        else if (idx == 1) vec.y = v;
        else vec.z = v;
        if (prop.keyframes.empty()) {
            prop.base_value = vec;
        } else {
            auto k = std::ranges::lower_bound(prop.keyframes, t, {}, &Keyframe::time);
            if (k != prop.keyframes.end() && k->time == t) k->value = vec;
            else prop.keyframes.insert(k, Keyframe{t, vec});
        }
    };

    const auto setScalar = [](AnimatedProperty& prop, TimeTicks t, double v) {
        if (prop.keyframes.empty()) {
            prop.base_value = v;
        } else {
            auto k = std::ranges::lower_bound(prop.keyframes, t, {}, &Keyframe::time);
            if (k != prop.keyframes.end() && k->time == t) k->value = v;
            else prop.keyframes.insert(k, Keyframe{t, v});
        }
    };

    const EntityId kMergeAnchor = next_entity_id();
    const EntityId kMergePos = next_entity_id();
    const EntityId kMergeScale = next_entity_id();
    const EntityId kMergeRot = next_entity_id();
    const EntityId kMergeOp = next_entity_id();

    QObject::connect(anchorX, &QDoubleSpinBox::valueChanged, panel, [setTransform, setVecComp, kMergeAnchor](double v) {
        setTransform(kMergeAnchor, [setVecComp, v](LayerState& l, TimeTicks t) { setVecComp(l.transform.anchor_point, t, 0, v); });
    });
    QObject::connect(anchorY, &QDoubleSpinBox::valueChanged, panel, [setTransform, setVecComp, kMergeAnchor](double v) {
        setTransform(kMergeAnchor, [setVecComp, v](LayerState& l, TimeTicks t) { setVecComp(l.transform.anchor_point, t, 1, v); });
    });
    QObject::connect(posX, &QDoubleSpinBox::valueChanged, panel, [setTransform, setVecComp, kMergePos](double v) {
        setTransform(kMergePos, [setVecComp, v](LayerState& l, TimeTicks t) { setVecComp(l.transform.position, t, 0, v); });
    });
    QObject::connect(posY, &QDoubleSpinBox::valueChanged, panel, [setTransform, setVecComp, kMergePos](double v) {
        setTransform(kMergePos, [setVecComp, v](LayerState& l, TimeTicks t) { setVecComp(l.transform.position, t, 1, v); });
    });
    QObject::connect(scaleX, &QDoubleSpinBox::valueChanged, panel, [setTransform, setVecComp, kMergeScale](double v) {
        setTransform(kMergeScale, [setVecComp, v](LayerState& l, TimeTicks t) { setVecComp(l.transform.scale, t, 0, v); });
    });
    QObject::connect(scaleY, &QDoubleSpinBox::valueChanged, panel, [setTransform, setVecComp, kMergeScale](double v) {
        setTransform(kMergeScale, [setVecComp, v](LayerState& l, TimeTicks t) { setVecComp(l.transform.scale, t, 1, v); });
    });
    QObject::connect(rotZ, &QDoubleSpinBox::valueChanged, panel, [setTransform, setScalar, kMergeRot](double v) {
        setTransform(kMergeRot, [setScalar, v](LayerState& l, TimeTicks t) { setScalar(l.transform.rotation_z, t, v); });
    });
    QObject::connect(opacity, &QDoubleSpinBox::valueChanged, panel, [setTransform, setScalar, kMergeOp](double v) {
        setTransform(kMergeOp, [setScalar, v](LayerState& l, TimeTicks t) { setScalar(l.opacity, t, v); });
    });
    QObject::connect(blendCombo, &QComboBox::activated, panel, [setTransform](int idx) {
        setTransform(kInvalidEntityId, [idx](LayerState& l, TimeTicks) { l.blend = static_cast<BlendMode>(idx); });
    });
    QObject::connect(resetBtn, &QToolButton::clicked, panel, [&session, setTransform] {
        const auto comp = session.snapshot();
        if (!comp)
            return;
        setTransform(kInvalidEntityId, [comp](LayerState& l, TimeTicks) {
            l.transform.anchor_point.keyframes.clear();
            l.transform.anchor_point.base_value = glm::dvec3(comp->width * 0.5, comp->height * 0.5, 0.0);
            l.transform.position.keyframes.clear();
            l.transform.position.base_value = glm::dvec3(comp->width * 0.5, comp->height * 0.5, 0.0);
            l.transform.scale.keyframes.clear();
            l.transform.scale.base_value = glm::dvec3(100.0, 100.0, 100.0);
            l.transform.rotation_z.keyframes.clear();
            l.transform.rotation_z.base_value = 0.0;
            l.opacity.keyframes.clear();
            l.opacity.base_value = 100.0;
        });
    });

    const auto refresh = [&session, swatch, layerTitle, resetBtn, anchorX, anchorY, posX, posY,
                          scaleX, scaleY, rotZ, opacity, blendCombo] {
        const auto comp = session.snapshot();
        const LayerState* layer = nullptr;
        if (comp) {
            const auto it = std::ranges::find(comp->layers, session.selectedLayer(), &LayerState::id);
            if (it != comp->layers.end())
                layer = &*it;
        }
        const bool enabled = (layer != nullptr && !layer->locked);
        resetBtn->setEnabled(enabled);
        for (auto* w : {static_cast<QWidget*>(anchorX), static_cast<QWidget*>(anchorY),
                        static_cast<QWidget*>(posX), static_cast<QWidget*>(posY),
                        static_cast<QWidget*>(scaleX), static_cast<QWidget*>(scaleY),
                        static_cast<QWidget*>(rotZ), static_cast<QWidget*>(opacity),
                        static_cast<QWidget*>(blendCombo)})
            w->setEnabled(enabled);

        if (!layer) {
            layerTitle->setText("No layer selected");
            swatch->setStyleSheet("background: #484848;");
            return;
        }
        const auto pal = layerLabelForKind(layer->kind);
        swatch->setStyleSheet(QString("background: %1; border: 1px solid #1c1c1c;").arg(pal.swatch.name()));
        layerTitle->setText(QString::fromStdString(layer->name));

        const TimeTicks t = session.playhead();
        const auto readVec = [t](const AnimatedProperty& p) {
            const auto v = evaluate_property_value_only(p, t);
            return std::holds_alternative<glm::dvec3>(v) ? std::get<glm::dvec3>(v) : glm::dvec3(0.0);
        };
        const auto readDbl = [t](const AnimatedProperty& p) {
            const auto v = evaluate_property_value_only(p, t);
            return std::holds_alternative<double>(v) ? std::get<double>(v) : 0.0;
        };
        const auto setVal = [](ScrubbableNumberEdit* ed, double v) {
            const QSignalBlocker b(ed);
            auto* le = ed->findChild<QLineEdit*>();
            if (!le || !le->hasFocus() || !le->isModified())
                ed->setValue(v);
        };

        const auto anc = readVec(layer->transform.anchor_point);
        const auto pos = readVec(layer->transform.position);
        const auto scl = readVec(layer->transform.scale);
        setVal(anchorX, anc.x);
        setVal(anchorY, anc.y);
        setVal(posX, pos.x);
        setVal(posY, pos.y);
        setVal(scaleX, scl.x);
        setVal(scaleY, scl.y);
        setVal(rotZ, readDbl(layer->transform.rotation_z));
        setVal(opacity, readDbl(layer->opacity));

        const QSignalBlocker bBlend(blendCombo);
        blendCombo->setCurrentIndex(std::clamp(static_cast<int>(layer->blend), 0, blendCombo->count() - 1));
    };

    QObject::connect(&session, &StudioSession::sceneChanged, panel, refresh);
    QObject::connect(&session, &StudioSession::selectionChanged, panel, refresh);
    QObject::connect(&session, &StudioSession::timeChanged, panel, refresh);
    refresh();
    return panel;
}

// Authentic AE 2026 Preview panel (matches ref3_panel1)
QWidget* makePreviewPanel(StudioSession& session)
{
    auto* panel = new QWidget;
    panel->setObjectName("preview-panel");
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(8, 6, 8, 6);
    layout->setSpacing(6);

    // Centered crisp flat transport strip
    auto* transport = new QHBoxLayout;
    transport->setSpacing(3);
    transport->addStretch(1);
    const auto makeBtn = [panel](IconId id, const QString& objName, const QString& tip, bool checkable = false) {
        auto* btn = new QToolButton(panel);
        btn->setObjectName(objName);
        btn->setProperty("aeFlat", true);
        btn->setToolTip(tip);
        btn->setIcon(makeIcon(id, 14, kTextSecondary, kAccentBlue));
        btn->setIconSize(QSize(14, 14));
        btn->setCheckable(checkable);
        btn->setFixedSize(26, 22);
        return btn;
    };

    auto* firstBtn = makeBtn(IconId::FirstFrame, "preview-first-frame", "First Frame (Home)");
    auto* prevBtn = makeBtn(IconId::PrevFrame, "preview-prev-frame", "Previous Frame (Page Up)");
    auto* playBtn = makeBtn(IconId::Play, "preview-play-toggle", "Play / Pause (Space)", true);
    auto* nextBtn = makeBtn(IconId::NextFrame, "preview-next-frame", "Next Frame (Page Down)");
    auto* lastBtn = makeBtn(IconId::LastFrame, "preview-last-frame", "Last Frame (End)");
    auto* loopBtn = makeBtn(IconId::Loop, "preview-loop-toggle", "Loop Work Area", true);
    loopBtn->setChecked(session.loopPlayback());

    transport->addWidget(firstBtn);
    transport->addWidget(prevBtn);
    transport->addWidget(playBtn);
    transport->addWidget(nextBtn);
    transport->addWidget(lastBtn);
    transport->addSpacing(6);
    transport->addWidget(loopBtn);
    transport->addStretch(1);
    layout->addLayout(transport);

    auto* infoGrid = new QGridLayout;
    infoGrid->setHorizontalSpacing(8);
    infoGrid->setVerticalSpacing(4);

    auto* shortcutLbl = new QLabel("Shortcut:", panel);
    shortcutLbl->setProperty("role", "muted");
    auto* shortcutCombo = new QComboBox(panel);
    shortcutCombo->setProperty("aeFlat", true);
    shortcutCombo->addItems({"Spacebar", "Numpad 0"});

    auto* cacheCheck = new QCheckBox("Cache Before Playback", panel);
    cacheCheck->setChecked(true);

    auto* rangeLbl = new QLabel("Range:", panel);
    rangeLbl->setProperty("role", "muted");
    auto* rangeCombo = new QComboBox(panel);
    rangeCombo->setProperty("aeFlat", true);
    rangeCombo->addItems({"Work Area", "Entire Duration"});

    auto* playFromLbl = new QLabel("Play From:", panel);
    playFromLbl->setProperty("role", "muted");
    auto* playFromCombo = new QComboBox(panel);
    playFromCombo->setProperty("aeFlat", true);
    playFromCombo->addItems({"Current Time", "Start of Range"});

    auto* fpsLblKey = new QLabel("Frame Rate:", panel);
    fpsLblKey->setProperty("role", "muted");
    auto* fpsLbl = new QLabel("24.00 fps", panel);
    fpsLbl->setProperty("role", "muted");

    auto* tcLblKey = new QLabel("Timecode:", panel);
    tcLblKey->setProperty("role", "muted");
    auto* tcLbl = new QLabel("0:00:00:00", panel);
    tcLbl->setProperty("role", "accent");

    infoGrid->addWidget(shortcutLbl, 0, 0, Qt::AlignRight);
    infoGrid->addWidget(shortcutCombo, 0, 1);
    infoGrid->addWidget(cacheCheck, 1, 1);
    infoGrid->addWidget(rangeLbl, 2, 0, Qt::AlignRight);
    infoGrid->addWidget(rangeCombo, 2, 1);
    infoGrid->addWidget(playFromLbl, 3, 0, Qt::AlignRight);
    infoGrid->addWidget(playFromCombo, 3, 1);
    infoGrid->addWidget(fpsLblKey, 4, 0, Qt::AlignRight);
    infoGrid->addWidget(fpsLbl, 4, 1);
    infoGrid->addWidget(tcLblKey, 5, 0, Qt::AlignRight);
    infoGrid->addWidget(tcLbl, 5, 1);
    infoGrid->setColumnStretch(1, 1);
    layout->addLayout(infoGrid);
    layout->addStretch(1);

    QObject::connect(firstBtn, &QToolButton::clicked, &session, [&session] { session.jumpToWorkAreaEdge(false); });
    QObject::connect(prevBtn, &QToolButton::clicked, &session, [&session] { session.stepFrames(-1); });
    QObject::connect(playBtn, &QToolButton::clicked, &session, &StudioSession::togglePlayback);
    QObject::connect(nextBtn, &QToolButton::clicked, &session, [&session] { session.stepFrames(1); });
    QObject::connect(lastBtn, &QToolButton::clicked, &session, [&session] { session.jumpToWorkAreaEdge(true); });
    QObject::connect(loopBtn, &QToolButton::toggled, &session, &StudioSession::setLoopPlayback);

    const auto sync = [&session, playBtn, tcLbl, fpsLbl] {
        const QSignalBlocker b(playBtn);
        playBtn->setChecked(session.playing());
        playBtn->setIcon(makeIcon(session.playing() ? IconId::Pause : IconId::Play, 14,
                                  session.playing() ? kAccentBlue : kTextPrimary));
        if (const auto comp = session.snapshot()) {
            tcLbl->setText(formatTC(session.playhead(), comp->frame_rate));
            fpsLbl->setText(QString("%1 fps").arg(comp->frame_rate.value(), 0, 'f', 2));
        }
    };
    QObject::connect(&session, &StudioSession::playbackChanged, panel, sync);
    QObject::connect(&session, &StudioSession::timeChanged, panel, sync);
    QObject::connect(&session, &StudioSession::sceneChanged, panel, sync);
    sync();
    return panel;
}

// Compact AE 2026 Align panel (matches ref6_panel4)
QWidget* makeAlignPanel(StudioSession& session)
{
    auto* panel = new QWidget;
    panel->setObjectName("align-panel");
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(8, 5, 8, 5);
    layout->setSpacing(5);

    auto* targetRow = new QHBoxLayout;
    auto* lbl = new QLabel("Align Layers to:", panel);
    lbl->setProperty("role", "muted");
    auto* targetCombo = new QComboBox(panel);
    targetCombo->setProperty("aeFlat", true);
    targetCombo->addItem("Composition");
    targetRow->addWidget(lbl);
    targetRow->addWidget(targetCombo, 1);
    layout->addLayout(targetRow);

    auto* row = new QHBoxLayout;
    row->setSpacing(4);
    const std::array<std::tuple<IconId, QString, QString, StudioSession::AlignOp>, 6> defs{{
        {IconId::AlignLeft, "align-left", "Align Left Edges", StudioSession::AlignOp::Left},
        {IconId::AlignCenterH, "align-center-h", "Align Horizontal Centers", StudioSession::AlignOp::CenterH},
        {IconId::AlignRight, "align-right", "Align Right Edges", StudioSession::AlignOp::Right},
        {IconId::AlignTop, "align-top", "Align Top Edges", StudioSession::AlignOp::Top},
        {IconId::AlignCenterV, "align-center-v", "Align Vertical Centers", StudioSession::AlignOp::CenterV},
        {IconId::AlignBottom, "align-bottom", "Align Bottom Edges", StudioSession::AlignOp::Bottom},
    }};
    for (const auto& [iconId, objName, tip, op] : defs) {
        auto* btn = new QToolButton(panel);
        btn->setObjectName(objName);
        btn->setProperty("aeFlat", true);
        btn->setToolTip(tip);
        btn->setIcon(makeIcon(iconId, 14, kTextSecondary));
        btn->setIconSize(QSize(14, 14));
        btn->setFixedSize(26, 22);
        QObject::connect(btn, &QToolButton::clicked, &session, [&session, op] { session.alignSelectedLayers(op); });
        row->addWidget(btn);
    }
    row->addStretch(1);
    layout->addLayout(row);
    layout->addStretch(1);
    return panel;
}

// Classic AE 2026 2-column RGBA + XY Info panel (matches ref6_panel4)
QWidget* makeInfoPanel(StudioSession& session)
{
    auto* panel = new QWidget;
    panel->setObjectName("info-panel");
    auto* grid = new QGridLayout(panel);
    grid->setContentsMargins(10, 5, 10, 5);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(2);

    const auto makeMuted = [panel](const QString& txt) {
        auto* l = new QLabel(txt, panel);
        l->setProperty("role", "muted");
        return l;
    };

    auto* rVal = makeMuted("--");
    auto* gVal = makeMuted("--");
    auto* bVal = makeMuted("--");
    auto* aVal = makeMuted("--");
    auto* xVal = makeMuted("0.0");
    auto* yVal = makeMuted("0.0");
    auto* compLbl = new QLabel(panel);
    compLbl->setProperty("role", "muted");
    auto* frameLbl = new QLabel(panel);
    frameLbl->setProperty("role", "accent");

    grid->addWidget(makeMuted("R:"), 0, 0);
    grid->addWidget(rVal, 0, 1);
    grid->addWidget(makeMuted("X:"), 0, 2);
    grid->addWidget(xVal, 0, 3);

    grid->addWidget(makeMuted("G:"), 1, 0);
    grid->addWidget(gVal, 1, 1);
    grid->addWidget(makeMuted("Y:"), 1, 2);
    grid->addWidget(yVal, 1, 3);

    grid->addWidget(makeMuted("B:"), 2, 0);
    grid->addWidget(bVal, 2, 1);
    grid->addWidget(makeMuted("Comp:"), 2, 2);
    grid->addWidget(compLbl, 2, 3);

    grid->addWidget(makeMuted("A:"), 3, 0);
    grid->addWidget(aVal, 3, 1);
    grid->addWidget(makeMuted("TC:"), 3, 2);
    grid->addWidget(frameLbl, 3, 3);

    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(3, 2);
    grid->setRowStretch(4, 1);

    const auto sync = [&session, xVal, yVal, compLbl, frameLbl] {
        if (const auto comp = session.snapshot()) {
            compLbl->setText(QString("%1\u00d7%2").arg(comp->width).arg(comp->height));
            frameLbl->setText(formatTC(session.playhead(), comp->frame_rate));
            const auto it = std::ranges::find(comp->layers, session.selectedLayer(), &LayerState::id);
            if (it != comp->layers.end()) {
                const auto v = evaluate_property_value_only(it->transform.position, session.playhead());
                if (const auto* p = std::get_if<glm::dvec3>(&v)) {
                    xVal->setText(QString::number(p->x, 'f', 1));
                    yVal->setText(QString::number(p->y, 'f', 1));
                }
            }
        }
    };
    QObject::connect(&session, &StudioSession::sceneChanged, panel, sync);
    QObject::connect(&session, &StudioSession::timeChanged, panel, sync);
    QObject::connect(&session, &StudioSession::selectionChanged, panel, sync);
    sync();
    return panel;
}

// Seamless AE 2026 Effects & Presets panel (matches ref4_panel2)
QWidget* makeEffectsPresetsPanel(StudioSession& session, QLineEdit*& searchOut)
{
    auto* panel = new QWidget;
    panel->setObjectName("effects-presets-panel");
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* searchWrap = new QWidget(panel);
    searchWrap->setStyleSheet("background: #323232; border-bottom: 1px solid #252525;");
    auto* sLayout = new QHBoxLayout(searchWrap);
    sLayout->setContentsMargins(7, 4, 7, 4);
    searchOut = new QLineEdit(searchWrap);
    searchOut->setObjectName("effects-search");
    searchOut->setProperty("aeSearch", true);
    searchOut->setAccessibleName("Search effects and presets");
    searchOut->setPlaceholderText("Search");
    searchOut->setClearButtonEnabled(true);
    searchOut->setFixedHeight(20);
    sLayout->addWidget(searchOut);
    layout->addWidget(searchWrap);

    auto* tree = new QTreeWidget(panel);
    tree->setObjectName("effects-presets-tree");
    tree->setAccessibleName("Effects and presets");
    tree->setHeaderHidden(true);
    tree->setAlternatingRowColors(true);
    tree->setIndentation(12);
    tree->setUniformRowHeights(true);

    const QIcon folderIcon = makeIcon(IconId::Folder, 13, kTextSecondary);
    const QIcon fxIcon = makeIcon(IconId::Fx, 13, kAccentBlue);

    const auto category = [tree, folderIcon, fxIcon](const QString& title, const QStringList& descriptors) {
        auto* group = new QTreeWidgetItem(tree, {title});
        group->setIcon(0, folderIcon);
        group->setForeground(0, kTextPrimary);
        for (const QString& id : descriptors) {
            QFile descriptor(":/effects/" + id + ".meta.json");
            if (!descriptor.open(QIODevice::ReadOnly))
                continue;
            const auto effect = QJsonDocument::fromJson(descriptor.readAll()).object();
            const auto name = effect.value("display_name").toString();
            if (!name.isEmpty()) {
                auto* item = new QTreeWidgetItem(group, {name});
                item->setIcon(0, fxIcon);
                item->setData(0, Qt::UserRole, effect.value("id").toString());
            }
        }
        return group;
    };

    category("Blur & Sharpen", {"blur_mocurves", "unsharp_mask"})->setExpanded(true);
    category("Color Correction", {"brightness_contrast", "curves", "hue_sat", "change_color", "fill", "invert", "tritone"})->setExpanded(true);
    category("Distort", {"motion_tile", "ripple_dissolve", "turbulent_displace"});
    category("Layer Styles", {"bevel_alpha", "drop_shadow"});
    category("Stylize", {"deep_glow", "edge_rays", "stylize_folded", "stylize_led", "stylize_jpeg"})->setExpanded(true);
    category("Time", {"time_jitter"});
    layout->addWidget(tree, 1);

    QObject::connect(tree, &QTreeWidget::itemDoubleClicked, panel, [&session](QTreeWidgetItem* item) {
        const auto id = item->data(0, Qt::UserRole).toString();
        if (!id.isEmpty())
            applyStudioEffect(session, id);
    });
    QObject::connect(searchOut, &QLineEdit::textChanged, tree, [tree](const QString& query) {
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            auto* group = tree->topLevelItem(i);
            bool found = false;
            for (int j = 0; j < group->childCount(); ++j) {
                auto* item = group->child(j);
                const bool match = group->text(0).contains(query, Qt::CaseInsensitive)
                    || item->text(0).contains(query, Qt::CaseInsensitive);
                item->setHidden(!match);
                found |= match;
            }
            group->setHidden(!found);
            group->setExpanded(!query.isEmpty() ? found : i < 2 || i == 4);
        }
    });
    return panel;
}
