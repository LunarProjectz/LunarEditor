#include "icons.hpp"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

#include <cmath>
#include <numbers>

namespace lunar::ui {

namespace {

QPixmap renderPixmap(IconId id, int size, const QColor& color, bool active, qreal dpr)
{
    const int px = std::max(1, qRound(size * dpr));
    QPixmap pixmap(px, px);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    drawIcon(painter, id, QRectF(0.0, 0.0, size, size), color, active);
    return pixmap;
}

} // namespace

void drawIcon(QPainter& painter, IconId id, const QRectF& rect, const QColor& color, bool active)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    const double s = std::min(rect.width(), rect.height());
    const double ox = rect.x() + (rect.width() - s) * 0.5;
    const double oy = rect.y() + (rect.height() - s) * 0.5;
    painter.translate(ox, oy);
    painter.scale(s / 16.0, s / 16.0);

    const QPen stroke(color, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    const QPen thinStroke(color, 1.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(stroke);
    painter.setBrush(Qt::NoBrush);

    switch (id) {
    case IconId::Select: {
        QPolygonF arrow{{4.0, 2.0}, {4.0, 13.0}, {6.8, 10.4}, {9.1, 14.2}, {10.7, 13.3}, {8.4, 9.6}, {12.2, 9.6}};
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(arrow);
        break;
    }
    case IconId::Hand: {
        painter.drawRoundedRect(QRectF(4.8, 6.2, 6.4, 6.6), 2.2, 2.2);
        painter.drawLine(QPointF(5.5, 6.5), QPointF(5.5, 3.2));
        painter.drawLine(QPointF(7.4, 6.2), QPointF(7.4, 2.2));
        painter.drawLine(QPointF(9.3, 6.2), QPointF(9.3, 2.6));
        painter.drawLine(QPointF(11.1, 6.6), QPointF(11.1, 4.0));
        painter.drawLine(QPointF(4.8, 9.2), QPointF(2.8, 7.6));
        break;
    }
    case IconId::Zoom: {
        painter.drawEllipse(QPointF(6.8, 6.8), 4.2, 4.2);
        painter.drawLine(QPointF(10.0, 10.0), QPointF(13.6, 13.6));
        break;
    }
    case IconId::Rotate: {
        painter.drawArc(QRectF(2.5, 2.5, 11.0, 11.0), 35 * 16, 265 * 16);
        QPolygonF head{{13.2, 4.0}, {10.4, 4.5}, {12.5, 6.8}};
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(head);
        break;
    }
    case IconId::Camera: {
        painter.drawRoundedRect(QRectF(2.0, 5.0, 8.6, 6.2), 1.2, 1.2);
        QPolygonF lens{{10.6, 7.0}, {14.2, 5.2}, {14.2, 11.0}, {10.6, 9.2}};
        painter.drawPolygon(lens);
        break;
    }
    case IconId::Anchor: {
        painter.drawEllipse(QPointF(8.0, 8.0), 3.0, 3.0);
        painter.drawLine(QPointF(8.0, 2.0), QPointF(8.0, 5.0));
        painter.drawLine(QPointF(8.0, 11.0), QPointF(8.0, 14.0));
        painter.drawLine(QPointF(2.0, 8.0), QPointF(5.0, 8.0));
        painter.drawLine(QPointF(11.0, 8.0), QPointF(14.0, 8.0));
        break;
    }
    case IconId::ShapeRect: {
        painter.drawRect(QRectF(2.5, 3.5, 11.0, 9.0));
        break;
    }
    case IconId::ShapeEllipse: {
        painter.drawEllipse(QRectF(2.5, 3.5, 11.0, 9.0));
        break;
    }
    case IconId::ShapeStar: {
        QPolygonF star;
        for (int i = 0; i < 10; ++i) {
            const double angle = -std::numbers::pi * 0.5 + i * std::numbers::pi / 5.0;
            const double r = (i % 2 == 0) ? 6.0 : 2.6;
            star << QPointF(8.0 + r * std::cos(angle), 8.2 + r * std::sin(angle));
        }
        painter.drawPolygon(star);
        break;
    }
    case IconId::Pen: {
        QPainterPath nib;
        nib.moveTo(8.0, 2.0);
        nib.lineTo(12.2, 8.8);
        nib.lineTo(10.0, 13.5);
        nib.lineTo(6.0, 13.5);
        nib.lineTo(3.8, 8.8);
        nib.closeSubpath();
        painter.drawPath(nib);
        painter.drawLine(QPointF(8.0, 2.0), QPointF(8.0, 7.8));
        painter.drawEllipse(QPointF(8.0, 8.6), 1.1, 1.1);
        break;
    }
    case IconId::Text: {
        QFont f = painter.font();
        f.setPixelSize(13);
        f.setBold(true);
        painter.setFont(f);
        painter.setPen(color);
        painter.drawText(QRectF(0, 0, 16, 16), Qt::AlignCenter, QStringLiteral("T"));
        break;
    }
    case IconId::Snap: {
        QPainterPath magnet;
        magnet.moveTo(4.0, 3.5);
        magnet.lineTo(4.0, 9.0);
        magnet.arcTo(QRectF(4.0, 5.0, 8.0, 8.0), 180, 180);
        magnet.lineTo(12.0, 3.5);
        painter.drawPath(magnet);
        painter.drawLine(QPointF(3.0, 5.2), QPointF(5.2, 5.2));
        painter.drawLine(QPointF(10.8, 5.2), QPointF(13.0, 5.2));
        break;
    }
    case IconId::Eye: {
        QPainterPath lid;
        lid.moveTo(1.8, 8.0);
        lid.quadTo(8.0, 2.6, 14.2, 8.0);
        lid.quadTo(8.0, 13.4, 1.8, 8.0);
        painter.drawPath(lid);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(8.0, 8.0), 2.1, 2.1);
        break;
    }
    case IconId::Audio: {
        QPolygonF cone{{2.5, 6.2}, {5.4, 6.2}, {8.8, 3.4}, {8.8, 12.6}, {5.4, 9.8}, {2.5, 9.8}};
        painter.setBrush(active ? color : Qt::NoBrush);
        painter.drawPolygon(cone);
        painter.drawArc(QRectF(8.5, 5.2, 3.5, 5.6), -50 * 16, 100 * 16);
        painter.drawArc(QRectF(9.5, 3.4, 4.6, 9.2), -50 * 16, 100 * 16);
        break;
    }
    case IconId::Solo: {
        painter.setPen(thinStroke);
        painter.drawEllipse(QPointF(8.0, 8.0), 4.6, 4.6);
        if (active) {
            painter.setBrush(color);
            painter.setPen(Qt::NoPen);
            painter.drawEllipse(QPointF(8.0, 8.0), 2.7, 2.7);
        }
        break;
    }
    case IconId::Lock: {
        painter.drawRoundedRect(QRectF(3.5, 7.2, 9.0, 6.3), 1.2, 1.2);
        painter.drawArc(QRectF(5.2, 2.8, 5.6, 6.4), 0, 180 * 16);
        if (active) {
            painter.setBrush(color);
            painter.drawEllipse(QPointF(8.0, 10.3), 1.0, 1.0);
        }
        break;
    }
    case IconId::Shy: {
        painter.drawArc(QRectF(4.0, 4.2, 8.0, 7.6), 0, 180 * 16);
        painter.drawLine(QPointF(2.5, 11.2), QPointF(13.5, 11.2));
        painter.drawPoint(QPointF(6.4, 7.6));
        painter.drawPoint(QPointF(9.6, 7.6));
        break;
    }
    case IconId::Collapse: {
        painter.drawEllipse(QPointF(8.0, 8.0), 2.4, 2.4);
        for (int i = 0; i < 8; ++i) {
            const double a = i * std::numbers::pi * 0.25;
            painter.drawLine(QPointF(8.0 + 3.6 * std::cos(a), 8.0 + 3.6 * std::sin(a)),
                             QPointF(8.0 + 5.8 * std::cos(a), 8.0 + 5.8 * std::sin(a)));
        }
        break;
    }
    case IconId::QualityBest: {
        painter.drawLine(QPointF(3.0, 12.8), QPointF(13.0, 3.2));
        break;
    }
    case IconId::QualityDraft: {
        QPainterPath stair;
        stair.moveTo(3.0, 12.5);
        stair.lineTo(6.2, 12.5);
        stair.lineTo(6.2, 9.4);
        stair.lineTo(9.4, 9.4);
        stair.lineTo(9.4, 6.3);
        stair.lineTo(12.6, 6.3);
        stair.lineTo(12.6, 3.2);
        painter.drawPath(stair);
        break;
    }
    case IconId::Fx: {
        QFont f = painter.font();
        f.setPixelSize(10);
        f.setItalic(true);
        f.setBold(true);
        painter.setFont(f);
        painter.setPen(color);
        painter.drawText(QRectF(0, 0, 16, 16), Qt::AlignCenter, QStringLiteral("fx"));
        break;
    }
    case IconId::FrameBlend: {
        painter.drawRect(QRectF(2.5, 3.2, 6.5, 9.6));
        painter.drawRect(QRectF(7.0, 3.2, 6.5, 9.6));
        break;
    }
    case IconId::MotionBlur: {
        QColor faint = color;
        faint.setAlpha(120);
        painter.setPen(QPen(faint, 1.1));
        painter.drawEllipse(QPointF(5.0, 9.6), 3.0, 3.0);
        faint.setAlpha(180);
        painter.setPen(QPen(faint, 1.1));
        painter.drawEllipse(QPointF(7.8, 7.8), 3.1, 3.1);
        painter.setPen(stroke);
        painter.setBrush(active ? color : Qt::NoBrush);
        painter.drawEllipse(QPointF(10.6, 6.0), 3.2, 3.2);
        break;
    }
    case IconId::Adjustment: {
        painter.drawEllipse(QPointF(8.0, 8.0), 5.0, 5.0);
        QPainterPath half;
        half.moveTo(8.0, 3.0);
        half.arcTo(QRectF(3.0, 3.0, 10.0, 10.0), 90, 180);
        half.closeSubpath();
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPath(half);
        break;
    }
    case IconId::Layer3D: {
        QPolygonF top{{8.0, 2.2}, {13.4, 5.2}, {8.0, 8.2}, {2.6, 5.2}};
        QPolygonF left{{2.6, 5.2}, {8.0, 8.2}, {8.0, 13.8}, {2.6, 10.8}};
        QPolygonF right{{13.4, 5.2}, {8.0, 8.2}, {8.0, 13.8}, {13.4, 10.8}};
        painter.setPen(thinStroke);
        painter.drawPolygon(top);
        painter.drawPolygon(left);
        painter.drawPolygon(right);
        break;
    }
    case IconId::PickWhip: {
        QPainterPath spiral;
        for (int i = 0; i <= 40; ++i) {
            const double t = i / 40.0;
            const double angle = t * 4.4 * std::numbers::pi;
            const double r = 0.6 + t * 5.0;
            const QPointF pt(8.0 + r * std::cos(angle), 8.0 + r * std::sin(angle));
            if (i == 0)
                spiral.moveTo(pt);
            else
                spiral.lineTo(pt);
        }
        painter.setPen(thinStroke);
        painter.drawPath(spiral);
        break;
    }
    case IconId::Stopwatch: {
        painter.setPen(thinStroke);
        painter.drawEllipse(QPointF(8.0, 9.0), 4.6, 4.6);
        painter.drawLine(QPointF(6.2, 2.4), QPointF(9.8, 2.4));
        painter.drawLine(QPointF(8.0, 2.4), QPointF(8.0, 4.4));
        painter.drawLine(QPointF(8.0, 9.0), QPointF(8.0, 6.2));
        painter.drawLine(QPointF(8.0, 9.0), QPointF(10.3, 9.0));
        break;
    }
    case IconId::KeyframeDiamond: {
        QPolygonF d{{8.0, 3.0}, {13.0, 8.0}, {8.0, 13.0}, {3.0, 8.0}};
        painter.setBrush(active ? color : Qt::NoBrush);
        painter.drawPolygon(d);
        break;
    }
    case IconId::GraphEditor: {
        QPainterPath curve;
        curve.moveTo(2.4, 12.8);
        curve.cubicTo(5.6, 12.8, 5.2, 3.8, 8.4, 3.8);
        curve.cubicTo(11.4, 3.8, 11.2, 11.0, 13.8, 11.0);
        painter.drawPath(curve);
        painter.setBrush(color);
        painter.drawRect(QRectF(7.2, 2.6, 2.4, 2.4));
        painter.drawEllipse(QPointF(2.6, 12.6), 1.4, 1.4);
        painter.drawEllipse(QPointF(13.6, 11.0), 1.4, 1.4);
        break;
    }
    case IconId::Comp: {
        painter.setPen(thinStroke);
        painter.drawRect(QRectF(2.2, 3.0, 11.6, 10.0));
        painter.drawEllipse(QPointF(6.2, 7.6), 2.2, 2.2);
        QPolygonF tri{{8.2, 10.8}, {11.0, 5.4}, {12.8, 10.8}};
        painter.drawPolygon(tri);
        break;
    }
    case IconId::Folder: {
        QPainterPath p;
        p.moveTo(2.0, 4.0);
        p.lineTo(6.2, 4.0);
        p.lineTo(7.8, 5.8);
        p.lineTo(14.0, 5.8);
        p.lineTo(14.0, 12.5);
        p.lineTo(2.0, 12.5);
        p.closeSubpath();
        painter.setPen(thinStroke);
        painter.drawPath(p);
        break;
    }
    case IconId::Solid: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(3.0, 3.5, 10.0, 9.0));
        break;
    }
    case IconId::Null: {
        painter.setPen(thinStroke);
        painter.drawRect(QRectF(3.0, 3.0, 10.0, 10.0));
        painter.drawRect(QRectF(3.0, 3.0, 3.0, 3.0));
        break;
    }
    case IconId::Footage: {
        painter.setPen(thinStroke);
        painter.drawRect(QRectF(2.5, 3.0, 11.0, 10.0));
        painter.drawLine(QPointF(5.0, 3.0), QPointF(5.0, 13.0));
        painter.drawLine(QPointF(11.0, 3.0), QPointF(11.0, 13.0));
        break;
    }
    case IconId::GraphOptions: {
        drawIcon(painter, IconId::Eye, QRectF(0, 0, 16, 16), color, active);
        break;
    }
    case IconId::GraphType: {
        painter.drawLine(QPointF(2.5, 12.5), QPointF(13.5, 12.5));
        painter.drawLine(QPointF(2.5, 12.5), QPointF(2.5, 3.0));
        QPainterPath c;
        c.moveTo(3.5, 11.0);
        c.cubicTo(6.5, 11.0, 8.5, 4.0, 13.0, 4.0);
        painter.drawPath(c);
        break;
    }
    case IconId::RefGraph: {
        painter.setPen(QPen(color, 1.1, Qt::DashLine));
        painter.drawLine(QPointF(2.5, 12.0), QPointF(13.5, 4.0));
        painter.setPen(stroke);
        QPainterPath c;
        c.moveTo(2.5, 12.0);
        c.cubicTo(6.5, 12.0, 9.5, 4.0, 13.5, 4.0);
        painter.drawPath(c);
        break;
    }
    case IconId::FitSelected: {
        painter.drawRect(QRectF(4.2, 4.2, 7.6, 7.6));
        painter.drawLine(QPointF(2.0, 4.5), QPointF(2.0, 2.0));
        painter.drawLine(QPointF(2.0, 2.0), QPointF(4.5, 2.0));
        painter.drawLine(QPointF(14.0, 11.5), QPointF(14.0, 14.0));
        painter.drawLine(QPointF(11.5, 14.0), QPointF(14.0, 14.0));
        break;
    }
    case IconId::FitAll: {
        painter.drawRect(QRectF(2.5, 2.5, 11.0, 11.0));
        painter.drawLine(QPointF(4.5, 8.0), QPointF(11.5, 8.0));
        painter.drawLine(QPointF(8.0, 4.5), QPointF(8.0, 11.5));
        break;
    }
    case IconId::AutoZoom: {
        painter.drawLine(QPointF(8.0, 2.5), QPointF(8.0, 13.5));
        painter.drawLine(QPointF(5.5, 5.0), QPointF(8.0, 2.5));
        painter.drawLine(QPointF(10.5, 5.0), QPointF(8.0, 2.5));
        painter.drawLine(QPointF(5.5, 11.0), QPointF(8.0, 13.5));
        painter.drawLine(QPointF(10.5, 11.0), QPointF(8.0, 13.5));
        break;
    }
    case IconId::SeparateDim: {
        painter.drawLine(QPointF(3.0, 13.0), QPointF(13.0, 13.0));
        painter.drawLine(QPointF(3.0, 13.0), QPointF(3.0, 3.0));
        painter.drawLine(QPointF(6.5, 9.5), QPointF(12.5, 3.5));
        break;
    }
    case IconId::InterpHold: {
        QPainterPath p;
        p.moveTo(2.5, 12.0);
        p.lineTo(8.5, 12.0);
        p.lineTo(8.5, 4.5);
        p.lineTo(13.5, 4.5);
        painter.drawPath(p);
        break;
    }
    case IconId::InterpLinear: {
        painter.drawLine(QPointF(2.5, 12.5), QPointF(8.0, 4.5));
        painter.drawLine(QPointF(8.0, 4.5), QPointF(13.5, 12.5));
        break;
    }
    case IconId::InterpAutoBezier: {
        QPainterPath p;
        p.moveTo(2.5, 11.5);
        p.cubicTo(5.0, 4.0, 11.0, 4.0, 13.5, 11.5);
        painter.drawPath(p);
        painter.drawLine(QPointF(5.0, 5.8), QPointF(11.0, 5.8));
        painter.setBrush(color);
        painter.drawEllipse(QPointF(8.0, 5.8), 1.5, 1.5);
        break;
    }
    case IconId::EasyEase: {
        QPolygonF hg{{4.0, 3.0}, {12.0, 3.0}, {9.4, 8.0}, {12.0, 13.0}, {4.0, 13.0}, {6.6, 8.0}};
        painter.setBrush(active ? color : Qt::NoBrush);
        painter.drawPolygon(hg);
        break;
    }
    case IconId::EasyEaseIn: {
        QPolygonF p{{4.0, 3.0}, {12.0, 3.0}, {9.0, 8.0}, {12.0, 13.0}, {4.0, 13.0}};
        painter.setBrush(active ? color : Qt::NoBrush);
        painter.drawPolygon(p);
        break;
    }
    case IconId::EasyEaseOut: {
        QPolygonF p{{4.0, 3.0}, {12.0, 3.0}, {12.0, 13.0}, {4.0, 13.0}, {7.0, 8.0}};
        painter.setBrush(active ? color : Qt::NoBrush);
        painter.drawPolygon(p);
        break;
    }
    case IconId::Presets: {
        QPainterPath c;
        c.moveTo(2.5, 12.5);
        c.cubicTo(7.5, 12.5, 7.0, 3.5, 13.5, 3.5);
        painter.drawPath(c);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(6.2, 12.5), 1.3, 1.3);
        painter.drawEllipse(QPointF(9.8, 3.5), 1.3, 1.3);
        break;
    }
    case IconId::SafeGuides: {
        painter.setPen(thinStroke);
        painter.drawRect(QRectF(2.0, 3.0, 12.0, 10.0));
        painter.drawRect(QRectF(4.2, 5.0, 7.6, 6.0));
        painter.drawLine(QPointF(8.0, 6.8), QPointF(8.0, 9.2));
        painter.drawLine(QPointF(6.8, 8.0), QPointF(9.2, 8.0));
        break;
    }
    case IconId::MaskPath: {
        painter.setPen(thinStroke);
        painter.drawRect(QRectF(3.0, 3.5, 10.0, 9.0));
        painter.setBrush(color);
        painter.drawRect(QRectF(2.0, 2.5, 2.2, 2.2));
        painter.drawRect(QRectF(11.8, 2.5, 2.2, 2.2));
        painter.drawRect(QRectF(2.0, 11.3, 2.2, 2.2));
        painter.drawRect(QRectF(11.8, 11.3, 2.2, 2.2));
        break;
    }
    case IconId::Snapshot: {
        painter.drawRoundedRect(QRectF(2.2, 4.6, 11.6, 8.2), 1.4, 1.4);
        painter.drawEllipse(QPointF(8.0, 8.7), 2.3, 2.3);
        painter.drawLine(QPointF(5.5, 4.6), QPointF(6.5, 3.0));
        painter.drawLine(QPointF(6.5, 3.0), QPointF(9.5, 3.0));
        painter.drawLine(QPointF(9.5, 3.0), QPointF(10.5, 4.6));
        break;
    }
    case IconId::Roi: {
        painter.setPen(thinStroke);
        painter.drawRect(QRectF(2.2, 3.0, 11.6, 10.0));
        painter.setPen(QPen(color, 1.0, Qt::DashLine));
        painter.drawRect(QRectF(5.0, 5.5, 6.0, 5.0));
        break;
    }
    case IconId::TransparencyGrid: {
        painter.setPen(thinStroke);
        painter.drawRect(QRectF(2.5, 2.5, 11.0, 11.0));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                if ((r + c) % 2 == 0)
                    painter.drawRect(QRectF(2.8 + c * 3.5, 2.8 + r * 3.5, 3.4, 3.4));
        break;
    }
    case IconId::FirstFrame: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(3.0, 4.0, 1.8, 8.0));
        painter.drawPolygon(QPolygonF{{12.5, 4.0}, {5.6, 8.0}, {12.5, 12.0}});
        break;
    }
    case IconId::PrevFrame: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF{{11.5, 4.0}, {4.5, 8.0}, {11.5, 12.0}});
        break;
    }
    case IconId::Play: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF{{4.5, 3.2}, {12.8, 8.0}, {4.5, 12.8}});
        break;
    }
    case IconId::Pause: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(4.2, 3.5, 2.6, 9.0));
        painter.drawRect(QRectF(9.2, 3.5, 2.6, 9.0));
        break;
    }
    case IconId::NextFrame: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF{{4.5, 4.0}, {11.5, 8.0}, {4.5, 12.0}});
        break;
    }
    case IconId::LastFrame: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF{{3.5, 4.0}, {10.4, 8.0}, {3.5, 12.0}});
        painter.drawRect(QRectF(11.2, 4.0, 1.8, 8.0));
        break;
    }
    case IconId::Loop: {
        painter.drawArc(QRectF(2.8, 3.8, 10.4, 8.4), 25 * 16, 290 * 16);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF{{13.2, 5.2}, {10.4, 5.2}, {12.6, 7.6}});
        break;
    }
    case IconId::AlignLeft: {
        painter.drawLine(QPointF(3.0, 2.2), QPointF(3.0, 13.8));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(5.0, 4.0, 8.0, 3.0));
        painter.drawRect(QRectF(5.0, 9.0, 5.0, 3.0));
        break;
    }
    case IconId::AlignCenterH: {
        painter.drawLine(QPointF(8.0, 2.2), QPointF(8.0, 13.8));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(3.2, 4.0, 9.6, 3.0));
        painter.drawRect(QRectF(5.0, 9.0, 6.0, 3.0));
        break;
    }
    case IconId::AlignRight: {
        painter.drawLine(QPointF(13.0, 2.2), QPointF(13.0, 13.8));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(3.0, 4.0, 8.0, 3.0));
        painter.drawRect(QRectF(6.0, 9.0, 5.0, 3.0));
        break;
    }
    case IconId::AlignTop: {
        painter.drawLine(QPointF(2.2, 3.0), QPointF(13.8, 3.0));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(4.0, 5.0, 3.0, 8.0));
        painter.drawRect(QRectF(9.0, 5.0, 3.0, 5.0));
        break;
    }
    case IconId::AlignCenterV: {
        painter.drawLine(QPointF(2.2, 8.0), QPointF(13.8, 8.0));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(4.0, 3.2, 3.0, 9.6));
        painter.drawRect(QRectF(9.0, 5.0, 3.0, 6.0));
        break;
    }
    case IconId::AlignBottom: {
        painter.drawLine(QPointF(2.2, 13.0), QPointF(13.8, 13.0));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(4.0, 3.0, 3.0, 8.0));
        painter.drawRect(QRectF(9.0, 6.0, 3.0, 5.0));
        break;
    }
    case IconId::DistributeH: {
        painter.drawLine(QPointF(2.5, 2.5), QPointF(2.5, 13.5));
        painter.drawLine(QPointF(13.5, 2.5), QPointF(13.5, 13.5));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(6.4, 4.2, 3.2, 7.6));
        break;
    }
    case IconId::DistributeV: {
        painter.drawLine(QPointF(2.5, 2.5), QPointF(13.5, 2.5));
        painter.drawLine(QPointF(2.5, 13.5), QPointF(13.5, 13.5));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(4.2, 6.4, 7.6, 3.2));
        break;
    }
    case IconId::Hamburger: {
        painter.drawLine(QPointF(3.0, 4.5), QPointF(13.0, 4.5));
        painter.drawLine(QPointF(3.0, 8.0), QPointF(13.0, 8.0));
        painter.drawLine(QPointF(3.0, 11.5), QPointF(13.0, 11.5));
        break;
    }
    case IconId::Close: {
        painter.drawLine(QPointF(4.2, 4.2), QPointF(11.8, 11.8));
        painter.drawLine(QPointF(11.8, 4.2), QPointF(4.2, 11.8));
        break;
    }
    case IconId::Maximize: {
        painter.setPen(thinStroke);
        painter.drawRect(QRectF(3.0, 3.0, 10.0, 10.0));
        painter.drawLine(QPointF(3.0, 5.6), QPointF(13.0, 5.6));
        break;
    }
    case IconId::Search: {
        painter.drawEllipse(QPointF(6.8, 6.8), 3.8, 3.8);
        painter.drawLine(QPointF(9.6, 9.6), QPointF(13.4, 13.4));
        break;
    }
    case IconId::Trash: {
        painter.setPen(thinStroke);
        painter.drawLine(QPointF(3.0, 4.4), QPointF(13.0, 4.4));
        painter.drawLine(QPointF(6.2, 2.6), QPointF(9.8, 2.6));
        painter.drawRect(QRectF(4.4, 4.4, 7.2, 9.0));
        painter.drawLine(QPointF(6.8, 6.6), QPointF(6.8, 11.4));
        painter.drawLine(QPointF(9.2, 6.6), QPointF(9.2, 11.4));
        break;
    }
    case IconId::NewComp: {
        drawIcon(painter, IconId::Comp, QRectF(0, 0, 16, 16), color, active);
        break;
    }
    case IconId::NewFolder: {
        drawIcon(painter, IconId::Folder, QRectF(0, 0, 16, 16), color, active);
        break;
    }
    }

    painter.restore();
}

QIcon makeIcon(IconId id, int size, const QColor& color, const QColor& activeColor)
{
    QIcon icon;
    icon.addPixmap(renderPixmap(id, size, color, false, 1.0), QIcon::Normal, QIcon::Off);
    icon.addPixmap(renderPixmap(id, size, color, false, 2.0), QIcon::Normal, QIcon::Off);
    icon.addPixmap(renderPixmap(id, size, activeColor, true, 1.0), QIcon::Normal, QIcon::On);
    icon.addPixmap(renderPixmap(id, size, activeColor, true, 2.0), QIcon::Normal, QIcon::On);
    icon.addPixmap(renderPixmap(id, size, QColor("#636363"), false, 1.0), QIcon::Disabled, QIcon::Off);
    icon.addPixmap(renderPixmap(id, size, QColor("#636363"), false, 2.0), QIcon::Disabled, QIcon::Off);
    return icon;
}

} // namespace lunar::ui
