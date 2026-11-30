#include "widgets.hpp"
#include "../workspace/session.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

#include <algorithm>
#include <array>

namespace {

enum Artwork : unsigned { Sky = 1, Stars = 2, Disc = 4, Rim = 8, Title = 16 };

QImage drawComposition(unsigned visible)
{
    QImage image(1920, 1080, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(2, 2);
    const QPointF moon(480, 246);
    if (visible & Sky) {
        QLinearGradient sky(0, 0, 0, 540);
        sky.setColorAt(0, "#090e15");
        sky.setColorAt(0.72, "#122832");
        sky.setColorAt(1, "#0a131a");
        painter.fillRect(QRect(0, 0, 960, 514), sky);
        QRadialGradient haze(moon, 330);
        haze.setColorAt(0.25, QColor(67, 183, 179, 135));
        haze.setColorAt(0.48, QColor(35, 105, 117, 76));
        haze.setColorAt(1, QColor(20, 53, 69, 0));
        painter.fillRect(QRect(0, 0, 960, 514), haze);
    }

    if (visible & Stars) {
        painter.setPen(Qt::NoPen);
        for (int i = 0; i < 230; ++i) {
            const int x = (i * 389 + i * i * 13) % 950 + 5;
            const int y = (i * 239 + i * i * 7) % 405 + 5;
            if (QLineF(QPointF(x, y), moon).length() < 111)
                continue;
            painter.setBrush(QColor(178, 221, 224, 50 + (i * 17) % 105));
            const double radius = i % 13 == 0 ? 1.25 : 0.53;
            painter.drawEllipse(QPointF(x, y), radius, radius);
        }

        painter.save();
        painter.translate(moon);
        painter.rotate(-22);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(133, 205, 210, 100), 1));
        painter.drawEllipse(QRectF(-275, -53, 550, 106));
        painter.setPen(QPen(QColor(110, 166, 180, 49), 1, Qt::DashLine));
        painter.drawEllipse(QRectF(-296, -68, 592, 136));
        painter.restore();
    }

    if (visible & Disc) {
        QLinearGradient surface(408, 158, 533, 334);
        surface.setColorAt(0, "#19363f");
        surface.setColorAt(1, "#080d15");
        painter.setBrush(surface);
        painter.setPen(QPen(QColor("#649a9e"), 1));
        painter.drawEllipse(moon, 109, 109);
    }

    if (visible & Rim) {
        const QRectF rim(moon.x() - 109, moon.y() - 109, 218, 218);
        painter.setBrush(Qt::NoBrush);
        for (int band = 8; band > 0; --band) {
            painter.setPen(QPen(QColor(119, 242, 225, 15), band * 2.0));
            painter.drawArc(rim, 42 * 16, 143 * 16);
        }
        painter.setPen(QPen(QColor("#c8fff3"), 2));
        painter.drawArc(rim, 43 * 16, 138 * 16);
    }

    if (visible & Title) {
        painter.setPen(QPen(QColor(117, 186, 188, 46), 1));
        painter.drawLine(96, 392, 864, 392);
        painter.drawLine(480, 382, 480, 403);
        QFont title("Avenir Next");
        title.setPixelSize(43);
        title.setWeight(QFont::DemiBold);
        title.setLetterSpacing(QFont::AbsoluteSpacing, 12);
        painter.setFont(title);
        painter.setPen(QColor("#dcf2f1"));
        painter.drawText(QRect(0, 419, 960, 60), Qt::AlignCenter, "PENUMBRA");
    }

    return image;
}

class Preview final : public QWidget {
public:
    Preview()
    {
        setMinimumSize(290, 190);
        setFocusPolicy(Qt::StrongFocus);
        setAccessibleName("Composition preview");
    }

    void setComposition(const lunar::CompState& comp, unsigned visible)
    {
        const QSize size(comp.width, comp.height);
        if (size == frameSize_ && visible == visibleArtwork_)
            return;
        frameSize_ = size;
        if (visible != visibleArtwork_) {
            visibleArtwork_ = visible;
            artwork_ = visible ? drawComposition(visible) : QImage{};
        }
        refresh();
    }

    void setZoom(int percent) { zoom_ = percent; update(); }
    void setCheckerboard(bool show) { checkerboard_ = show; update(); }
    void setResolution(int divisor) { divisor_ = divisor; refresh(); }
    void setChannel(int channel) { channel_ = channel; refresh(); }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), QColor("#101217"));
        const QSize available = size() - QSize(44, 40);
        const QSize frame = zoom_ == 0 ? frameSize_.scaled(available, Qt::KeepAspectRatio)
                                       : frameSize_ * (zoom_ / 100.0);
        const QRect bounds(QPoint((width() - frame.width()) / 2, (height() - frame.height()) / 2), frame);
        const QRect visible = bounds.intersected(rect());
        painter.fillRect(visible, QColor("#171a20"));
        if (checkerboard_) {
            constexpr int tile = 12;
            for (int y = visible.top(); y <= visible.bottom(); y += tile) {
                for (int x = visible.left(); x <= visible.right(); x += tile) {
                    if (((x - visible.left()) / tile + (y - visible.top()) / tile) % 2 == 0)
                        painter.fillRect(QRect(x, y, tile, tile).intersected(visible), QColor("#242933"));
                }
            }
        }
        painter.setRenderHint(QPainter::SmoothPixmapTransform, divisor_ == 1);
        painter.drawImage(bounds, display_);
        painter.setPen(QColor("#3b4852"));
        painter.drawRect(bounds.adjusted(-1, -1, 0, 0));
    }

private:
    void refresh()
    {
        display_ = visibleArtwork_ ? artwork_.scaled(artwork_.size() / divisor_, Qt::IgnoreAspectRatio,
                                                 Qt::SmoothTransformation) : QImage{};
        if (channel_ != 0) {
            display_ = display_.convertToFormat(QImage::Format_ARGB32);
            for (int y = 0; y < display_.height(); ++y) {
                auto* row = reinterpret_cast<QRgb*>(display_.scanLine(y));
                for (int x = 0; x < display_.width(); ++x) {
                    const QRgb pixel = row[x];
                    const int value = channel_ == 1 ? qRed(pixel) : channel_ == 2 ? qGreen(pixel)
                        : channel_ == 3 ? qBlue(pixel) : qAlpha(pixel);
                    row[x] = qRgba(value, value, value, channel_ == 4 ? 255 : qAlpha(pixel));
                }
            }
        }
        update();
    }

    QImage artwork_;
    QSize frameSize_;
    unsigned visibleArtwork_ = 0;
    QImage display_;
    int zoom_ = 0;
    int divisor_ = 1;
    int channel_ = 0;
    bool checkerboard_ = true;
};

} // namespace

QWidget* makePreview(StudioSession& session)
{
    auto* panel = new QWidget;
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto* preview = new Preview;
    layout->addWidget(preview, 1);

    auto* controls = new QHBoxLayout;
    controls->setContentsMargins(12, 7, 12, 7);
    controls->setSpacing(7);
    auto* zoom = new QComboBox;
    zoom->setAccessibleName("Preview zoom");
    zoom->addItems({"Fit", "25%", "50%", "100%"});
    auto* resolution = new QComboBox;
    resolution->setAccessibleName("Preview resolution");
    resolution->addItems({"Full", "Half", "Quarter"});
    auto* channel = new QComboBox;
    channel->setAccessibleName("Preview channel");
    channel->addItems({"RGB", "Red", "Green", "Blue", "Alpha"});
    auto* transparency = new QCheckBox("Transparency");
    transparency->setChecked(true);
    controls->addWidget(zoom);
    controls->addWidget(resolution);
    controls->addWidget(channel);
    controls->addWidget(transparency);
    controls->addStretch();
    auto* dimensions = new QLabel;
    controls->addWidget(dimensions);
    const auto demoId = session.snapshot()->id;
    const auto refresh = [&session, preview, dimensions, demoId] {
        const auto comp = session.snapshot();
        dimensions->setText(QString("%1 × %2   /   %3 fps")
                                .arg(comp->width).arg(comp->height).arg(comp->frame_rate.value()));
        preview->setAccessibleName(QString::fromStdString(comp->name) + " composition preview");
        unsigned visible = 0;
        if (comp->id == demoId) {
            // The original procedural illustration follows layer visibility and trims.
            constexpr std::array artwork{std::pair{"Deep Sky", Sky}, std::pair{"Star Field", Stars},
                std::pair{"Lunar Disc", Disc}, std::pair{"Eclipse Rim", Rim}, std::pair{"Title", Title}};
            const auto time = session.playhead();
            for (const auto& layer : comp->layers) {
                if (!layer.enabled || time < layer.in_point || time >= layer.out_point)
                    continue;
                const auto item = std::ranges::find_if(artwork, [&layer](auto entry) { return layer.name == entry.first; });
                if (item != artwork.end())
                    visible |= item->second;
            }
        }
        preview->setComposition(*comp, visible);
    };
    QObject::connect(&session, &StudioSession::sceneChanged, panel, refresh);
    QObject::connect(&session, &StudioSession::timeChanged, panel, refresh);
    refresh();
    layout->addLayout(controls);

    QObject::connect(zoom, &QComboBox::currentIndexChanged, preview, [preview](int index) {
        constexpr int levels[] = {0, 25, 50, 100};
        preview->setZoom(levels[index]);
    });
    QObject::connect(resolution, &QComboBox::currentIndexChanged, preview,
                     [preview](int index) { preview->setResolution(1 << index); });
    QObject::connect(channel, &QComboBox::currentIndexChanged, preview, &Preview::setChannel);
    QObject::connect(transparency, &QCheckBox::toggled, preview, &Preview::setCheckerboard);
    return panel;
}
