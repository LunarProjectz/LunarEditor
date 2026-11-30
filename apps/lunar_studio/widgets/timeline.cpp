#include "widgets.hpp"
#include "../workspace/session.hpp"
#include "lunar/core/evaluator.hpp"

#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>

#include <algorithm>
#include <QWidget>

#include <array>

namespace {

using namespace lunar;

constexpr int track = 665;
constexpr int ruler = 69;
constexpr int rowHeight = 32;
constexpr int start = track + 14;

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

class Timeline final : public QWidget {
public:
    explicit Timeline(StudioSession& session) : session_(session)
    {
        setMinimumSize(840, 266);
        setFocusPolicy(Qt::StrongFocus);
        setAccessibleName("Composition timeline");
        setObjectName("timeline-tracks");
        details_->setAttribute(Qt::WA_TransparentForMouseEvents);
        details_->setStyleSheet("background: #1e222a; color: #85e0d3; padding-left: 14px;");
        const auto refresh = [this] {
            const auto comp = session_.snapshot();
            const int rowsHeight = ruler + static_cast<int>(comp->layers.size()) * rowHeight;
            setMinimumHeight(std::max(266, rowsHeight + (session_.reveal() == StudioSession::Reveal::None ? 0 : 29)));
            const auto layer = std::ranges::find(comp->layers, session_.selectedLayer(), &LayerState::id);
            const auto value = layer == comp->layers.end() ? QString{}
                : revealedProperties(*layer, session_.reveal(), session_.playhead());
            details_->setText(value.isEmpty() ? "No matching properties" : value);
            details_->setVisible(session_.reveal() != StudioSession::Reveal::None);
            update();
        };
        connect(&session, &StudioSession::sceneChanged, this, refresh);
        connect(&session, &StudioSession::timeChanged, this, refresh);
        connect(&session, &StudioSession::selectionChanged, this, refresh);
        connect(&session, &StudioSession::revealChanged, this, refresh);
        refresh();
    }

protected:
    void resizeEvent(QResizeEvent*) override
    {
        details_->setGeometry(0, height() - 29, width(), 29);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton)
            return;
        const auto comp = session_.snapshot();
        const auto position = event->position().toPoint();
        if (position.x() >= start && position.y() < ruler) {
            const auto offset = std::clamp(position.x() - start, 0, width() - start - 40);
            const TimeTicks span = width() - start - 40;
            const auto time = comp->duration / span * offset + comp->duration % span * offset / span;
            session_.seek(time);
        } else if (position.y() >= ruler) {
            const auto index = static_cast<std::size_t>((position.y() - ruler) / rowHeight);
            if (index < comp->layers.size()) {
                session_.selectLayer(comp->layers[index].id);
                if (position.x() >= 164 && position.x() < 164 + 9 * 33)
                    session_.toggleLayerSwitch((position.x() - 164) / 33);
            }
        }
    }

    void paintEvent(QPaintEvent*) override
    {
        const auto comp = session_.snapshot();
        const auto& layers = comp->layers;
        const int span = width() - start - 40;
        const auto timeX = [span, &comp](TimeTicks time) {
            return start + static_cast<int>(span * (static_cast<double>(std::clamp(time, TimeTicks{0}, comp->duration))
                                                     / std::max<TimeTicks>(1, comp->duration)));
        };
        const auto currentFrame = frame_from_ticks(session_.playhead(), comp->frame_rate);
        const auto nominalFps = std::max(1, qRound(comp->frame_rate.value()));
        const auto seconds = currentFrame / nominalFps;
        const auto timecode = QString("%1:%2:%3:%4").arg(seconds / 3600, 2, 10, QChar('0'))
            .arg(seconds / 60 % 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0'))
            .arg(currentFrame % nominalFps, 2, 10, QChar('0'));
        const QColor accent("#85e0d3");
        const QColor muted("#a1aaba");
        const QColor line("#303640");

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), QColor("#171a20"));
        painter.fillRect(QRect(0, 0, track, height()), QColor("#1e222a"));
        const auto label = [&painter](int x, int y, int w, int h, const QString& value,
                                      const QColor& color, Qt::Alignment align = Qt::AlignLeft) {
            painter.setPen(color);
            painter.drawText(QRect(x, y, w, h), align | Qt::AlignVCenter, value);
        };
        QFont mono("Menlo");
        mono.setPixelSize(12);
        painter.setFont(mono);
        label(15, 0, 140, 37, timecode, accent);
        label(147, 0, 270, 37, QString("%1   /   %2 fps").arg(QString::fromStdString(comp->name)).arg(comp->frame_rate.value()), muted);
        painter.setPen(line);
        painter.drawLine(0, 38, width(), 38);
        label(15, 39, 145, 30, "Layer", muted);
        constexpr std::array<const char*, 9> switches{"Vis", "Shy", "Col", "Q", "FX", "FB", "MB", "Adj", "3D"};
        for (int i = 0; i < static_cast<int>(switches.size()); ++i)
            label(161 + i * 33, 39, 30, 30, switches[i], muted, Qt::AlignHCenter);
        label(465, 39, 70, 30, "Mode", muted);
        label(532, 39, 64, 30, "Matte", muted);
        label(602, 39, 61, 30, "Parent", muted);

        for (int i = 0; i < static_cast<int>(layers.size()); ++i) {
            const auto& layer = layers[i];
            const int y = ruler + i * rowHeight;
            const bool selected = layer.id == session_.selectedLayer();
            const QColor color = layer.blend == BlendMode::Add ? QColor("#78d8cb")
                : layer.blend == BlendMode::Screen ? QColor("#b8a17c") : layerColor(layer.kind);
            painter.fillRect(QRect(0, y, track, rowHeight), QColor(selected ? "#263d42" : i % 2 == 0 ? "#21252d" : "#1d2028"));
            painter.fillRect(QRect(track, y, width() - track, rowHeight), QColor(i % 2 == 0 ? "#1a1d24" : "#171a20"));
            painter.setPen(line);
            painter.drawLine(0, y, width(), y);
            painter.fillRect(QRect(0, y + 1, 3, rowHeight - 1), selected ? accent : QColor("#22262f"));
            label(15, y, 23, rowHeight, QString::number(i + 1), muted);
            painter.fillRect(QRect(39, y + 11, 10, 10), color);
            label(58, y, 101, rowHeight, QString::fromStdString(layer.name), QColor("#e2e8ee"));
            const std::array states{layer.enabled, layer.shy, layer.collapse_transformations, false,
                layer.effects_enabled, layer.frame_blend, layer.motion_blur,
                layer.kind == LayerKind::Adjustment, layer.three_d};
            for (int s = 0; s < static_cast<int>(switches.size()); ++s) {
                const QRect chip(164 + s * 33, y + 7, 24, 18);
                painter.setPen(QColor(states[s] ? "#425d60" : "#333943"));
                painter.setBrush(QColor(states[s] ? "#30484c" : "#222730"));
                painter.drawRoundedRect(chip, 3, 3);
                label(chip.x(), chip.y(), chip.width(), chip.height(),
                      states[s] ? QString::fromUtf8(switches[s]) : QStringLiteral("·"),
                      states[s] ? accent : muted, Qt::AlignHCenter);
            }
            label(465, y, 65, rowHeight, layer.blend == BlendMode::Add ? "Add" : layer.blend == BlendMode::Screen ? "Screen" : "Normal", muted);
            label(532, y, 64, rowHeight, layer.track_matte_layer_id ? "Linked" : "—", muted);
            label(602, y, 61, rowHeight, layer.parent_id ? "Linked" : "—", muted);
        }

        painter.setPen(line);
        painter.drawLine(track, 0, track, height());
        painter.drawLine(0, ruler + static_cast<int>(layers.size()) * rowHeight,
                         width(), ruler + static_cast<int>(layers.size()) * rowHeight);
        const auto step = std::max(kTicksPerSecond / 4, comp->duration / 64);
        const int tickInterval = span >= 320 ? 4 : span >= 160 ? 8 : 16;
        for (TimeTicks time = 0; time <= comp->duration; time += step) {
            const auto tick = time / step;
            const int x = timeX(time);
            const bool major = tick % 4 == 0;
            painter.setPen(line);
            painter.drawLine(x, major ? 55 : 64, x, major ? height() : ruler);
            if (tick % tickInterval == 0)
                label(x - 13, 38, 39, 20, QString("%1s").arg(seconds_from_ticks(time), 0, 'g', 3), muted, Qt::AlignHCenter);
            if (comp->duration - time < step)
                break;
        }
        const int workStart = timeX(comp->work_area_start);
        const int workEnd = timeX(comp->work_area_end);
        painter.fillRect(QRect(workStart, 20, workEnd - workStart, 5), QColor("#384a54"));
        painter.fillRect(QRect(workStart, 19, 4, 7), accent);
        painter.fillRect(QRect(workEnd - 4, 19, 4, 7), accent);

        const int playhead = timeX(session_.playhead());
        for (int i = 0; i < static_cast<int>(layers.size()); ++i) {
            const auto& layer = layers[i];
            const int y = ruler + i * rowHeight;
            const bool selected = layer.id == session_.selectedLayer();
            const QColor color = layer.blend == BlendMode::Add ? QColor("#78d8cb")
                : layer.blend == BlendMode::Screen ? QColor("#b8a17c") : layerColor(layer.kind);
            QColor fill = color;
            fill.setAlpha(selected ? 90 : 44);
            const QRect clip(timeX(layer.in_point), y + 6, timeX(layer.out_point) - timeX(layer.in_point), 21);
            painter.fillRect(clip, fill);
            painter.fillRect(QRect(clip.topLeft(), QSize(clip.width(), 1)), color);
            if (clip.width() > 90)
                label(clip.x() + 8, clip.y(), clip.width() - 10, clip.height(),
                      QString::fromStdString(layer.name), QColor("#e2e8ee"));
        }
        painter.setPen(accent);
        painter.drawLine(playhead, 64, playhead, height());
        painter.setBrush(accent);
        painter.drawPolygon(QPolygon({{playhead - 6, 57}, {playhead + 6, 57}, {playhead + 6, 64},
                                      {playhead, 71}, {playhead - 6, 64}}));
    }

private:
    StudioSession& session_;
    QLabel* details_ = new QLabel(this);
};

} // namespace

QWidget* makeTimeline(StudioSession& session)
{
    auto* scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setMinimumSize(840, 266);
    scroll->setWidgetResizable(true);
    scroll->setWidget(new Timeline(session));
    return scroll;
}
