#include "widgets.hpp"

#include <QPainter>
#include <QWidget>

#include <array>

namespace {

struct DemoLayer {
    const char* name;
    QColor color;
    int inFrame;
    int outFrame;
    const char* mode;
    std::array<bool, 9> switches;
};

class Timeline final : public QWidget {
public:
    Timeline()
    {
        setMinimumSize(840, 266);
        setFocusPolicy(Qt::StrongFocus);
        setAccessibleName("Penumbra timeline");
        setAccessibleDescription("Five demo layers: Title, Eclipse Rim, Lunar Disc, Star Field, and Deep Sky. Eclipse Rim is selected. Switches are visibility, shy, collapse transformations, quality, effects, frame blending, motion blur, adjustment, and 3D.");
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        static const std::array<DemoLayer, 5> layers{{
            {"Title", QColor("#b4a3df"), 24, 192, "Normal", {true, false, false, false, false}},
            {"Eclipse Rim", QColor("#78d8cb"), 12, 192, "Add", {true, false, false, true, true, false, true, false, false}},
            {"Lunar Disc", QColor("#7c9bc9"), 0, 192, "Normal", {true, false, false, true, true, false, false, false, true}},
            {"Star Field", QColor("#b8a17c"), 0, 192, "Screen", {true, true, false, false, false}},
            {"Deep Sky", QColor("#82969e"), 0, 192, "Normal", {true, false, false, false, false}},
        }};
        constexpr int track = 665;
        constexpr int ruler = 69;
        constexpr int rowHeight = 32;
        constexpr int endFrame = 192;
        constexpr int currentFrame = 68;
        constexpr int start = track + 14;
        const int span = width() - start - 40;
        const auto frameX = [span](int frame) { return start + span * frame / endFrame; };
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
        label(15, 0, 140, 37, "00:00:02:20", accent);
        label(147, 0, 270, 37, "Penumbra   /   24 fps", muted);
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
            painter.fillRect(QRect(0, y, track, rowHeight), QColor(i == 1 ? "#263d42" : i % 2 == 0 ? "#21252d" : "#1d2028"));
            painter.fillRect(QRect(track, y, width() - track, rowHeight), QColor(i % 2 == 0 ? "#1a1d24" : "#171a20"));
            painter.setPen(line);
            painter.drawLine(0, y, width(), y);
            painter.fillRect(QRect(0, y + 1, 3, rowHeight - 1), i == 1 ? accent : QColor("#22262f"));
            label(15, y, 23, rowHeight, QString::number(i + 1), muted);
            painter.fillRect(QRect(39, y + 11, 10, 10), layer.color);
            label(58, y, 101, rowHeight, QString::fromUtf8(layer.name), QColor("#e2e8ee"));
            for (int s = 0; s < static_cast<int>(switches.size()); ++s) {
                const QRect chip(164 + s * 33, y + 7, 24, 18);
                painter.setPen(QColor(layer.switches[s] ? "#425d60" : "#333943"));
                painter.setBrush(QColor(layer.switches[s] ? "#30484c" : "#222730"));
                painter.drawRoundedRect(chip, 3, 3);
                label(chip.x(), chip.y(), chip.width(), chip.height(),
                      layer.switches[s] ? QString::fromUtf8(switches[s]) : QStringLiteral("·"),
                      layer.switches[s] ? accent : muted, Qt::AlignHCenter);
            }
            label(465, y, 65, rowHeight, QString::fromUtf8(layer.mode), muted);
            label(532, y, 64, rowHeight, "—", muted);
            label(602, y, 61, rowHeight, "—", muted);
        }

        painter.setPen(line);
        painter.drawLine(track, 0, track, height());
        painter.drawLine(0, ruler + static_cast<int>(layers.size()) * rowHeight,
                         width(), ruler + static_cast<int>(layers.size()) * rowHeight);
        for (int frame = 0; frame <= endFrame; frame += 6) {
            const int x = frameX(frame);
            const bool second = frame % 24 == 0;
            painter.setPen(line);
            painter.drawLine(x, second ? 55 : 64, x, second ? height() : ruler);
            const int tickInterval = span >= 320 ? 24 : span >= 160 ? 48 : 96;
            if (frame % tickInterval == 0)
                label(x - 13, 38, 39, 20, QString("%1s").arg(frame / 24), muted, Qt::AlignHCenter);
        }
        painter.fillRect(QRect(start, 20, span, 5), QColor("#384a54"));
        painter.fillRect(QRect(start, 19, 4, 7), accent);
        painter.fillRect(QRect(start + span - 4, 19, 4, 7), accent);

        const int playhead = frameX(currentFrame);
        for (int i = 0; i < static_cast<int>(layers.size()); ++i) {
            const auto& layer = layers[i];
            const int y = ruler + i * rowHeight;
            QColor fill = layer.color;
            fill.setAlpha(i == 1 ? 90 : 44);
            const QRect clip(frameX(layer.inFrame), y + 6, frameX(layer.outFrame) - frameX(layer.inFrame), 21);
            painter.fillRect(clip, fill);
            painter.fillRect(QRect(clip.topLeft(), QSize(clip.width(), 1)), layer.color);
            if (clip.width() > 90)
                label(clip.x() + 8, clip.y(), clip.width() - 10, clip.height(),
                      QString::fromUtf8(layer.name), QColor("#e2e8ee"));
        }
        painter.setPen(accent);
        painter.drawLine(playhead, 64, playhead, height());
        painter.setBrush(accent);
        painter.drawPolygon(QPolygon({{playhead - 6, 57}, {playhead + 6, 57}, {playhead + 6, 64},
                                      {playhead, 71}, {playhead - 6, 64}}));
    }
};

} // namespace

QWidget* makeTimeline()
{
    return new Timeline;
}
