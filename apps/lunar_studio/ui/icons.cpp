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

QColor withAlpha(const QColor& base, int alpha)
{
    QColor c = base;
    c.setAlpha(alpha);
    return c;
}

void drawFlyoutCorner(QPainter& painter, const QColor& color)
{
    painter.setBrush(withAlpha(color, 180));
    painter.setPen(Qt::NoPen);
    painter.drawPolygon(QPolygonF{{15.2, 12.6}, {15.2, 15.2}, {12.6, 15.2}});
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

    const QPen stroke(color, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    const QPen thinStroke(color, 1.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    const QColor cutout("#262626");
    painter.setPen(stroke);
    painter.setBrush(Qt::NoBrush);

    switch (id) {
    // --- Main AE Spectrum-Style Toolbar Tools (crisp filled geometric silhouettes) ---
    case IconId::Select: {
        // Crisp AE 2026 Selection pointer silhouette
        QPolygonF arrow{
            {3.8, 1.8}, {3.8, 13.4}, {6.8, 10.5}, {8.9, 14.4},
            {10.5, 13.6}, {8.4, 9.7}, {12.4, 9.7}};
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(arrow);
        break;
    }
    case IconId::Hand: {
        // Solid open-palm Adobe Hand tool silhouette with dark finger separation slits
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        // Palm base
        painter.drawRoundedRect(QRectF(4.6, 7.0, 7.2, 6.8), 2.8, 2.8);
        // Four solid fingers
        painter.drawRoundedRect(QRectF(4.6, 3.0, 1.65, 5.4), 0.8, 0.8);
        painter.drawRoundedRect(QRectF(6.45, 1.9, 1.65, 6.2), 0.8, 0.8);
        painter.drawRoundedRect(QRectF(8.3, 2.2, 1.65, 6.0), 0.8, 0.8);
        painter.drawRoundedRect(QRectF(10.15, 3.6, 1.65, 5.2), 0.8, 0.8);
        // Angled thumb
        QPainterPath thumb;
        thumb.moveTo(4.8, 8.6);
        thumb.lineTo(2.4, 6.6);
        thumb.quadTo(1.7, 7.2, 2.3, 8.2);
        thumb.lineTo(4.8, 11.4);
        thumb.closeSubpath();
        painter.drawPath(thumb);
        break;
    }
    case IconId::Zoom: {
        // Bold Adobe magnifying glass
        painter.setPen(QPen(color, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawEllipse(QPointF(6.7, 6.7), 4.2, 4.2);
        painter.setPen(QPen(color, 2.3, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(10.1, 10.1), QPointF(13.7, 13.7));
        break;
    }
    case IconId::Rotate: {
        // AE Rotation tool: crisp circular arrow + center pivot dot
        painter.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap));
        painter.drawArc(QRectF(2.6, 2.6, 10.8, 10.8), 40 * 16, 260 * 16);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF{{13.8, 3.5}, {10.0, 3.8}, {12.4, 6.9}});
        painter.drawEllipse(QPointF(8.0, 8.0), 1.45, 1.45);
        break;
    }
    case IconId::Camera: {
        // Iconic AE Unified Cinema Camera silhouette (dual film reels + matte-box lens)
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(4.4, 4.4), 2.1, 2.1);
        painter.drawEllipse(QPointF(8.6, 4.4), 2.1, 2.1);
        painter.drawRoundedRect(QRectF(2.2, 6.4, 8.2, 6.2), 1.1, 1.1);
        painter.drawPolygon(QPolygonF{{10.4, 8.1}, {14.2, 6.3}, {14.2, 12.6}, {10.4, 10.8}});
        // Tiny dark reel centers for crispness
        painter.setBrush(cutout);
        painter.drawEllipse(QPointF(4.4, 4.4), 0.7, 0.7);
        painter.drawEllipse(QPointF(8.6, 4.4), 0.7, 0.7);
        drawFlyoutCorner(painter, color);
        break;
    }
    case IconId::Anchor: {
        // AE Pan Behind (Anchor Point) tool: 4 corner frame brackets + centered anchor crosshair
        painter.setPen(QPen(color, 1.25, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        // Top-left, top-right, bottom-left, bottom-right brackets
        painter.drawLine(QPointF(2.2, 5.0), QPointF(2.2, 2.2));
        painter.drawLine(QPointF(2.2, 2.2), QPointF(5.0, 2.2));
        painter.drawLine(QPointF(11.0, 2.2), QPointF(13.8, 2.2));
        painter.drawLine(QPointF(13.8, 2.2), QPointF(13.8, 5.0));
        painter.drawLine(QPointF(2.2, 11.0), QPointF(2.2, 13.8));
        painter.drawLine(QPointF(2.2, 13.8), QPointF(5.0, 13.8));
        painter.drawLine(QPointF(11.0, 13.8), QPointF(13.8, 13.8));
        painter.drawLine(QPointF(13.8, 13.8), QPointF(13.8, 11.0));
        // Centered anchor point crosshair
        painter.drawEllipse(QPointF(8.0, 8.0), 2.2, 2.2);
        painter.drawLine(QPointF(8.0, 4.3), QPointF(8.0, 5.8));
        painter.drawLine(QPointF(8.0, 10.2), QPointF(8.0, 11.7));
        painter.drawLine(QPointF(4.3, 8.0), QPointF(5.8, 8.0));
        painter.drawLine(QPointF(10.2, 8.0), QPointF(11.7, 8.0));
        break;
    }
    case IconId::ShapeRect: {
        // AE 2026 hollow outlined Rectangle Tool + bottom-right flyout corner
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(color, 1.55, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        painter.drawRect(QRectF(2.6, 3.6, 10.2, 8.6));
        drawFlyoutCorner(painter, color);
        break;
    }
    case IconId::ShapeEllipse: {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(color, 1.55, Qt::SolidLine));
        painter.drawEllipse(QRectF(2.6, 3.6, 10.2, 8.6));
        drawFlyoutCorner(painter, color);
        break;
    }
    case IconId::ShapeStar: {
        QPolygonF star;
        for (int i = 0; i < 10; ++i) {
            const double angle = -std::numbers::pi * 0.5 + i * std::numbers::pi / 5.0;
            const double r = (i % 2 == 0) ? 5.6 : 2.4;
            star << QPointF(7.6 + r * std::cos(angle), 8.1 + r * std::sin(angle));
        }
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(color, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPolygon(star);
        drawFlyoutCorner(painter, color);
        break;
    }
    case IconId::Pen: {
        // Classic 45-degree angled solid Adobe Fountain Pen Nib
        painter.save();
        painter.translate(8.0, 8.0);
        painter.rotate(-40.0);
        painter.translate(-8.0, -8.0);
        QPainterPath nib;
        nib.moveTo(8.0, 1.4);
        nib.lineTo(12.2, 7.6);
        nib.lineTo(10.4, 11.5);
        nib.lineTo(5.6, 11.5);
        nib.lineTo(3.8, 7.6);
        nib.closeSubpath();
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPath(nib);
        // Solid collar base
        painter.drawRoundedRect(QRectF(5.2, 12.2, 5.6, 2.2), 0.6, 0.6);
        // Crisp dark nib slit & vent hole
        painter.setPen(QPen(cutout, 1.1));
        painter.drawLine(QPointF(8.0, 1.4), QPointF(8.0, 7.4));
        painter.setBrush(cutout);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(8.0, 7.8), 1.15, 1.15);
        painter.restore();
        drawFlyoutCorner(painter, color);
        break;
    }
    case IconId::Text: {
        // Tall sleek Adobe serif Type Tool 'T' + flyout corner
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(3.0, 2.2, 9.6, 1.6));
        painter.drawRect(QRectF(3.0, 3.6, 1.3, 1.5));
        painter.drawRect(QRectF(11.3, 3.6, 1.3, 1.5));
        painter.drawRect(QRectF(7.0, 3.6, 1.7, 9.2));
        painter.drawRect(QRectF(5.0, 12.4, 5.6, 1.4));
        drawFlyoutCorner(painter, color);
        break;
    }
    case IconId::Snap: {
        // Solid filled U-magnet with clean tip dividers
        painter.setPen(QPen(color, 2.5, Qt::SolidLine, Qt::FlatCap));
        QPainterPath magnet;
        magnet.moveTo(4.2, 3.2);
        magnet.lineTo(4.2, 8.5);
        magnet.arcTo(QRectF(4.2, 4.8, 7.6, 7.6), 180, 180);
        magnet.lineTo(11.8, 3.2);
        painter.drawPath(magnet);
        // Pole cap separator cuts
        painter.setPen(QPen(cutout, 1.1, Qt::SolidLine, Qt::FlatCap));
        painter.drawLine(QPointF(2.7, 5.4), QPointF(5.7, 5.4));
        painter.drawLine(QPointF(10.3, 5.4), QPointF(13.3, 5.4));
        break;
    }

    // --- Iconic AE Timeline Switches (readable solid micro-silhouettes at 12-13px) ---
    case IconId::Eye: {
        // Classic AE Video Eyeball
        QPainterPath lid;
        lid.moveTo(1.5, 8.0);
        lid.quadTo(8.0, 2.4, 14.5, 8.0);
        lid.quadTo(8.0, 13.6, 1.5, 8.0);
        painter.setPen(QPen(color, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(lid);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(8.0, 8.0), 2.55, 2.55);
        painter.setBrush(cutout);
        painter.drawEllipse(QPointF(8.0, 8.0), 0.95, 0.95);
        break;
    }
    case IconId::Audio: {
        // Solid speaker cone + 2 crisp acoustic waves
        QPolygonF cone{{2.2, 6.0}, {5.2, 6.0}, {8.8, 3.0}, {8.8, 13.0}, {5.2, 10.0}, {2.2, 10.0}};
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(cone);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(color, 1.25, Qt::SolidLine, Qt::RoundCap));
        painter.drawArc(QRectF(8.2, 5.2, 3.6, 5.6), -52 * 16, 104 * 16);
        painter.drawArc(QRectF(9.4, 3.2, 4.8, 9.6), -52 * 16, 104 * 16);
        break;
    }
    case IconId::Solo: {
        // Classic AE Solo dot (solid filled circle)
        if (active) {
            painter.setBrush(color);
            painter.setPen(Qt::NoPen);
            painter.drawEllipse(QPointF(8.0, 8.0), 4.0, 4.0);
        } else {
            painter.setPen(QPen(color, 1.3));
            painter.drawEllipse(QPointF(8.0, 8.0), 4.0, 4.0);
            painter.setBrush(color);
            painter.setPen(Qt::NoPen);
            painter.drawEllipse(QPointF(8.0, 8.0), 1.6, 1.6);
        }
        break;
    }
    case IconId::Lock: {
        // Solid AE Padlock with crisp shackle + keyhole
        painter.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap));
        painter.setBrush(Qt::NoBrush);
        painter.drawArc(QRectF(5.0, 2.4, 6.0, 6.8), 0, 180 * 16);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(QRectF(3.3, 7.0, 9.4, 6.8), 1.2, 1.2);
        painter.setBrush(cutout);
        painter.drawEllipse(QPointF(8.0, 9.8), 1.05, 1.05);
        painter.drawRect(QRectF(7.55, 10.2, 0.9, 1.8));
        break;
    }
    case IconId::Shy: {
        // Iconic AE Kilroy peeking over a wall
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        // Wall ledge
        painter.drawRect(QRectF(2.0, 10.8, 12.0, 2.2));
        // Dome head peeking above wall
        QPainterPath head;
        head.moveTo(4.0, 10.8);
        head.arcTo(QRectF(4.0, 4.0, 8.0, 8.4), 0, 180);
        head.closeSubpath();
        painter.drawPath(head);
        // Tiny fingers on wall
        painter.drawEllipse(QPointF(3.3, 10.5), 1.0, 0.9);
        painter.drawEllipse(QPointF(12.7, 10.5), 1.0, 0.9);
        // Peeking eyes + nose cutout
        painter.setBrush(cutout);
        painter.drawEllipse(QPointF(6.5, 7.6), 0.85, 0.85);
        painter.drawEllipse(QPointF(9.5, 7.6), 0.85, 0.85);
        painter.setBrush(color);
        painter.drawRoundedRect(QRectF(7.1, 8.7, 1.8, 3.0), 0.8, 0.8);
        break;
    }
    case IconId::Collapse: {
        // Iconic AE Continuously Rasterize / Collapse Transformations Sunburst
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(8.0, 8.0), 2.5, 2.5);
        painter.setPen(QPen(color, 1.4, Qt::SolidLine, Qt::RoundCap));
        for (int i = 0; i < 8; ++i) {
            const double a = i * std::numbers::pi * 0.25;
            painter.drawLine(QPointF(8.0 + 3.8 * std::cos(a), 8.0 + 3.8 * std::sin(a)),
                             QPointF(8.0 + 6.1 * std::cos(a), 8.0 + 6.1 * std::sin(a)));
        }
        break;
    }
    case IconId::QualityBest: {
        // Crisp smooth diagonal slash (AE Best Quality)
        painter.setPen(QPen(color, 1.75, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(3.2, 12.8), QPointF(12.8, 3.2));
        break;
    }
    case IconId::QualityDraft: {
        // Crisp stepped diagonal staircase (AE Draft Quality)
        QPainterPath stair;
        stair.moveTo(2.8, 12.6);
        stair.lineTo(6.0, 12.6);
        stair.lineTo(6.0, 9.4);
        stair.lineTo(9.4, 9.4);
        stair.lineTo(9.4, 6.0);
        stair.lineTo(12.8, 6.0);
        stair.lineTo(12.8, 2.8);
        painter.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        painter.drawPath(stair);
        break;
    }
    case IconId::Fx: {
        // Hand-crafted razor-sharp vector italic 'fx' (AE Effects switch)
        painter.setPen(QPen(color, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        // Italic 'f'
        QPainterPath f;
        f.moveTo(7.4, 3.2);
        f.quadTo(5.3, 3.0, 4.8, 5.4);
        f.lineTo(3.5, 13.0);
        painter.drawPath(f);
        painter.drawLine(QPointF(2.7, 7.2), QPointF(6.5, 7.2));
        // Italic 'x'
        painter.drawLine(QPointF(8.3, 6.9), QPointF(12.8, 12.6));
        painter.drawLine(QPointF(13.0, 6.9), QPointF(8.0, 12.6));
        break;
    }
    case IconId::FrameBlend: {
        // Classic AE Filmstrip Frame Blending icon
        painter.setPen(QPen(color, 1.25, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        painter.drawRect(QRectF(2.4, 3.0, 11.2, 10.0));
        painter.drawLine(QPointF(5.2, 3.0), QPointF(5.2, 13.0));
        painter.drawLine(QPointF(10.8, 3.0), QPointF(10.8, 13.0));
        // Diagonal blend wedge inside frame
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF{{5.6, 12.4}, {10.4, 4.0}, {10.4, 12.4}});
        break;
    }
    case IconId::MotionBlur: {
        // Iconic AE 3 overlapping solid circles trailing up-right with progressive opacity
        painter.setPen(Qt::NoPen);
        painter.setBrush(withAlpha(color, 85));
        painter.drawEllipse(QPointF(4.8, 10.6), 3.1, 3.1);
        painter.setBrush(withAlpha(color, 165));
        painter.drawEllipse(QPointF(7.8, 8.0), 3.2, 3.2);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(10.8, 5.4), 3.3, 3.3);
        break;
    }
    case IconId::Adjustment: {
        // Iconic AE Half-Moon Adjustment Layer circle
        painter.setPen(QPen(color, 1.35));
        painter.drawEllipse(QPointF(8.0, 8.0), 5.1, 5.1);
        QPainterPath half;
        half.moveTo(8.0, 2.9);
        half.arcTo(QRectF(2.9, 2.9, 10.2, 10.2), 90, 180);
        half.closeSubpath();
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPath(half);
        break;
    }
    case IconId::Layer3D: {
        // Iconic AE Shaded Isometric 3D Cube (3 distinct face tones)
        const QPolygonF top{{8.0, 2.0}, {13.6, 5.0}, {8.0, 8.0}, {2.4, 5.0}};
        const QPolygonF left{{2.4, 5.0}, {8.0, 8.0}, {8.0, 14.0}, {2.4, 11.0}};
        const QPolygonF right{{13.6, 5.0}, {8.0, 8.0}, {8.0, 14.0}, {13.6, 11.0}};
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPolygon(top);
        painter.setBrush(withAlpha(color, 175));
        painter.drawPolygon(left);
        painter.setBrush(withAlpha(color, 95));
        painter.drawPolygon(right);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(withAlpha(color, 210), 0.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPolygon(top);
        painter.drawPolygon(left);
        painter.drawPolygon(right);
        break;
    }
    case IconId::PickWhip: {
        // Classic AE Parenting Spiral
        QPainterPath spiral;
        for (int i = 0; i <= 48; ++i) {
            const double t = i / 48.0;
            const double angle = t * 4.7 * std::numbers::pi;
            const double r = 0.8 + t * 5.0;
            const QPointF pt(8.0 + r * std::cos(angle), 8.0 + r * std::sin(angle));
            if (i == 0)
                spiral.moveTo(pt);
            else
                spiral.lineTo(pt);
        }
        painter.setPen(QPen(color, 1.25, Qt::SolidLine, Qt::RoundCap));
        painter.drawPath(spiral);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(8.0, 8.0), 1.2, 1.2);
        break;
    }
    case IconId::Stopwatch: {
        // Classic AE Keyframe Stopwatch
        painter.setPen(QPen(color, 1.3, Qt::SolidLine, Qt::RoundCap));
        painter.drawEllipse(QPointF(8.0, 9.2), 4.6, 4.6);
        // Top crown button
        painter.drawLine(QPointF(6.0, 2.4), QPointF(10.0, 2.4));
        painter.drawLine(QPointF(8.0, 2.4), QPointF(8.0, 4.5));
        // Diagonal side push button
        painter.drawLine(QPointF(11.4, 5.2), QPointF(12.6, 4.0));
        // Hands
        painter.drawLine(QPointF(8.0, 9.2), QPointF(8.0, 6.2));
        painter.drawLine(QPointF(8.0, 9.2), QPointF(10.5, 9.2));
        break;
    }
    case IconId::KeyframeDiamond: {
        QPolygonF d{{8.0, 2.8}, {13.2, 8.0}, {8.0, 13.2}, {2.8, 8.0}};
        painter.setBrush(active ? color : Qt::NoBrush);
        painter.setPen(QPen(color, 1.3));
        painter.drawPolygon(d);
        break;
    }
    case IconId::GraphEditor: {
        // Classic AE Graph Editor toggle icon (L-axes + smooth S-curve + keyframe nodes)
        painter.setPen(QPen(withAlpha(color, 150), 1.1, Qt::SolidLine, Qt::SquareCap));
        painter.drawLine(QPointF(2.2, 2.5), QPointF(2.2, 13.5));
        painter.drawLine(QPointF(2.2, 13.5), QPointF(14.0, 13.5));
        QPainterPath curve;
        curve.moveTo(3.2, 12.0);
        curve.cubicTo(6.2, 12.0, 6.4, 4.2, 9.4, 4.2);
        curve.cubicTo(11.8, 4.2, 11.8, 9.8, 13.8, 9.8);
        painter.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap));
        painter.drawPath(curve);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(8.1, 3.0, 2.5, 2.5));
        painter.drawRect(QRectF(2.2, 10.8, 2.3, 2.3));
        break;
    }

    // --- AE Timeline Footer & Pane Toggle Icons ---
    case IconId::SmallMountains: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF{{2.5, 12.0}, {6.2, 7.2}, {9.8, 12.0}});
        painter.drawPolygon(QPolygonF{{7.5, 12.0}, {10.6, 8.4}, {13.5, 12.0}});
        break;
    }
    case IconId::BigMountains: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF{{1.5, 13.0}, {6.4, 3.6}, {11.4, 13.0}});
        painter.drawPolygon(QPolygonF{{7.6, 13.0}, {11.3, 6.0}, {14.8, 13.0}});
        break;
    }
    case IconId::LayerSwitchesPane: {
        // AE 2026 bottom-left Layer Switches pane toggle
        painter.setPen(QPen(withAlpha(color, 210), 1.1));
        painter.drawRoundedRect(QRectF(1.6, 2.6, 12.8, 10.8), 1.6, 1.6);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(5.4, 8.0), 1.8, 1.8);
        painter.drawRect(QRectF(8.6, 6.2, 3.4, 3.6));
        break;
    }
    case IconId::TransferModesPane: {
        // AE 2026 bottom-left Transfer Controls pane toggle
        painter.setPen(QPen(withAlpha(color, 210), 1.1));
        painter.drawRoundedRect(QRectF(1.6, 2.6, 12.8, 10.8), 1.6, 1.6);
        painter.setPen(QPen(color, 1.15));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QPointF(6.4, 8.0), 2.4, 2.4);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(9.8, 8.0), 2.2, 2.2);
        break;
    }
    case IconId::InOutPane: {
        // AE 2026 bottom-left In/Out Duration pane toggle
        painter.setPen(QPen(withAlpha(color, 210), 1.1));
        painter.drawRoundedRect(QRectF(1.6, 2.6, 12.8, 10.8), 1.6, 1.6);
        painter.setPen(QPen(color, 1.35, Qt::SolidLine, Qt::SquareCap));
        painter.drawLine(QPointF(5.2, 5.2), QPointF(5.2, 10.8));
        painter.drawLine(QPointF(5.2, 5.2), QPointF(6.9, 5.2));
        painter.drawLine(QPointF(5.2, 10.8), QPointF(6.9, 10.8));
        painter.drawLine(QPointF(10.8, 5.2), QPointF(10.8, 10.8));
        painter.drawLine(QPointF(9.1, 5.2), QPointF(10.8, 5.2));
        painter.drawLine(QPointF(9.1, 10.8), QPointF(10.8, 10.8));
        break;
    }

    // --- Asset & Layer Type Icons ---
    case IconId::Comp: {
        // Iconic AE Composition emblem (film frame with circle + triangle + square)
        painter.setPen(QPen(color, 1.2));
        painter.drawRect(QRectF(1.8, 2.8, 12.4, 10.4));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(5.4, 6.8), 1.8, 1.8);
        painter.drawRect(QRectF(4.0, 8.8, 3.0, 2.6));
        painter.drawPolygon(QPolygonF{{7.6, 11.4}, {10.4, 5.4}, {12.8, 11.4}});
        break;
    }
    case IconId::Folder: {
        // Classic solid Adobe Folder icon
        QPainterPath p;
        p.moveTo(1.8, 3.8);
        p.lineTo(6.2, 3.8);
        p.lineTo(7.6, 5.4);
        p.lineTo(14.2, 5.4);
        p.lineTo(14.2, 12.6);
        p.lineTo(1.8, 12.6);
        p.closeSubpath();
        painter.setBrush(withAlpha(color, 210));
        painter.setPen(Qt::NoPen);
        painter.drawPath(p);
        break;
    }
    case IconId::Solid: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(QRectF(2.8, 3.4, 10.4, 9.2), 1.0, 1.0);
        break;
    }
    case IconId::Null: {
        painter.setPen(QPen(color, 1.25));
        painter.drawRect(QRectF(3.0, 3.0, 10.0, 10.0));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(3.0, 3.0, 3.4, 3.4));
        break;
    }
    case IconId::Footage: {
        painter.setPen(QPen(color, 1.2));
        painter.drawRect(QRectF(2.2, 3.0, 11.6, 10.0));
        painter.drawLine(QPointF(4.8, 3.0), QPointF(4.8, 13.0));
        painter.drawLine(QPointF(11.2, 3.0), QPointF(11.2, 13.0));
        painter.drawLine(QPointF(2.2, 6.2), QPointF(4.8, 6.2));
        painter.drawLine(QPointF(2.2, 9.8), QPointF(4.8, 9.8));
        painter.drawLine(QPointF(11.2, 6.2), QPointF(13.8, 6.2));
        painter.drawLine(QPointF(11.2, 9.8), QPointF(13.8, 9.8));
        break;
    }

    // --- Graph Editor Bottom Toolbar ---
    case IconId::GraphOptions: {
        drawIcon(painter, IconId::Eye, QRectF(0, 0, 16, 16), color, active);
        break;
    }
    case IconId::GraphType: {
        painter.setPen(QPen(withAlpha(color, 160), 1.1));
        painter.drawLine(QPointF(2.4, 12.8), QPointF(13.8, 12.8));
        painter.drawLine(QPointF(2.4, 12.8), QPointF(2.4, 2.8));
        painter.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap));
        QPainterPath c;
        c.moveTo(3.4, 11.2);
        c.cubicTo(6.6, 11.2, 8.4, 3.8, 13.2, 3.8);
        painter.drawPath(c);
        break;
    }
    case IconId::RefGraph: {
        painter.setPen(QPen(withAlpha(color, 160), 1.1, Qt::DashLine));
        painter.drawLine(QPointF(2.5, 12.0), QPointF(13.5, 4.0));
        painter.setPen(QPen(color, 1.45, Qt::SolidLine, Qt::RoundCap));
        QPainterPath c;
        c.moveTo(2.5, 12.0);
        c.cubicTo(6.5, 12.0, 9.5, 4.0, 13.5, 4.0);
        painter.drawPath(c);
        break;
    }
    case IconId::FitSelected: {
        painter.setPen(QPen(color, 1.3));
        painter.drawRect(QRectF(4.4, 4.4, 7.2, 7.2));
        painter.drawLine(QPointF(2.0, 4.5), QPointF(2.0, 2.0));
        painter.drawLine(QPointF(2.0, 2.0), QPointF(4.5, 2.0));
        painter.drawLine(QPointF(14.0, 11.5), QPointF(14.0, 14.0));
        painter.drawLine(QPointF(11.5, 14.0), QPointF(14.0, 14.0));
        break;
    }
    case IconId::FitAll: {
        painter.setPen(QPen(color, 1.25));
        painter.drawLine(QPointF(2.5, 5.5), QPointF(2.5, 2.5));
        painter.drawLine(QPointF(2.5, 2.5), QPointF(5.5, 2.5));
        painter.drawLine(QPointF(10.5, 2.5), QPointF(13.5, 2.5));
        painter.drawLine(QPointF(13.5, 2.5), QPointF(13.5, 5.5));
        painter.drawLine(QPointF(2.5, 10.5), QPointF(2.5, 13.5));
        painter.drawLine(QPointF(2.5, 13.5), QPointF(5.5, 13.5));
        painter.drawLine(QPointF(10.5, 13.5), QPointF(13.5, 13.5));
        painter.drawLine(QPointF(13.5, 13.5), QPointF(13.5, 10.5));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(5.5, 5.5, 5.0, 5.0));
        break;
    }
    case IconId::AutoZoom: {
        painter.setPen(QPen(color, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawLine(QPointF(8.0, 2.5), QPointF(8.0, 13.5));
        painter.drawLine(QPointF(5.4, 5.2), QPointF(8.0, 2.5));
        painter.drawLine(QPointF(10.6, 5.2), QPointF(8.0, 2.5));
        painter.drawLine(QPointF(5.4, 10.8), QPointF(8.0, 13.5));
        painter.drawLine(QPointF(10.6, 10.8), QPointF(8.0, 13.5));
        break;
    }
    case IconId::SeparateDim: {
        painter.setPen(QPen(color, 1.35, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(3.0, 13.0), QPointF(13.0, 13.0));
        painter.drawLine(QPointF(3.0, 13.0), QPointF(3.0, 3.0));
        painter.drawLine(QPointF(6.2, 9.8), QPointF(12.6, 3.4));
        break;
    }
    case IconId::InterpHold: {
        QPainterPath p;
        p.moveTo(2.4, 12.2);
        p.lineTo(8.4, 12.2);
        p.lineTo(8.4, 4.2);
        p.lineTo(13.6, 4.2);
        painter.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        painter.drawPath(p);
        break;
    }
    case IconId::InterpLinear: {
        painter.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawLine(QPointF(2.4, 12.6), QPointF(8.0, 4.2));
        painter.drawLine(QPointF(8.0, 4.2), QPointF(13.6, 12.6));
        break;
    }
    case IconId::InterpAutoBezier: {
        QPainterPath p;
        p.moveTo(2.4, 11.8);
        p.cubicTo(5.0, 4.0, 11.0, 4.0, 13.6, 11.8);
        painter.setPen(QPen(color, 1.45, Qt::SolidLine, Qt::RoundCap));
        painter.drawPath(p);
        painter.drawLine(QPointF(4.8, 5.6), QPointF(11.2, 5.6));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(8.0, 5.6), 1.6, 1.6);
        break;
    }
    case IconId::EasyEase: {
        QPolygonF hg{{3.8, 2.8}, {12.2, 2.8}, {9.4, 8.0}, {12.2, 13.2}, {3.8, 13.2}, {6.6, 8.0}};
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(hg);
        break;
    }
    case IconId::EasyEaseIn: {
        QPolygonF p{{3.8, 2.8}, {12.2, 2.8}, {9.0, 8.0}, {12.2, 13.2}, {3.8, 13.2}};
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(p);
        break;
    }
    case IconId::EasyEaseOut: {
        QPolygonF p{{3.8, 2.8}, {12.2, 2.8}, {12.2, 13.2}, {3.8, 13.2}, {7.0, 8.0}};
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(p);
        break;
    }
    case IconId::Presets: {
        QPainterPath c;
        c.moveTo(2.5, 12.5);
        c.cubicTo(7.5, 12.5, 7.0, 3.5, 13.5, 3.5);
        painter.setPen(QPen(color, 1.45, Qt::SolidLine, Qt::RoundCap));
        painter.drawPath(c);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(6.2, 12.5), 1.4, 1.4);
        painter.drawEllipse(QPointF(9.8, 3.5), 1.4, 1.4);
        break;
    }

    // --- Viewer, Transport & Align Icons ---
    case IconId::SafeGuides: {
        painter.setPen(thinStroke);
        painter.drawRect(QRectF(2.0, 3.0, 12.0, 10.0));
        painter.drawRect(QRectF(4.2, 5.0, 7.6, 6.0));
        painter.drawLine(QPointF(8.0, 6.6), QPointF(8.0, 9.4));
        painter.drawLine(QPointF(6.6, 8.0), QPointF(9.4, 8.0));
        break;
    }
    case IconId::MaskPath: {
        painter.setPen(thinStroke);
        painter.drawRect(QRectF(3.0, 3.5, 10.0, 9.0));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(1.9, 2.4, 2.3, 2.3));
        painter.drawRect(QRectF(11.8, 2.4, 2.3, 2.3));
        painter.drawRect(QRectF(1.9, 11.3, 2.3, 2.3));
        painter.drawRect(QRectF(11.8, 11.3, 2.3, 2.3));
        break;
    }
    case IconId::Snapshot: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(QRectF(2.0, 4.8, 12.0, 8.2), 1.4, 1.4);
        painter.drawPolygon(QPolygonF{{5.2, 4.8}, {6.4, 3.0}, {9.6, 3.0}, {10.8, 4.8}});
        painter.setBrush(cutout);
        painter.drawEllipse(QPointF(8.0, 8.9), 2.3, 2.3);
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
        painter.drawRect(QRectF(2.4, 2.4, 11.2, 11.2));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                if ((r + c) % 2 == 0)
                    painter.drawRect(QRectF(2.7 + c * 3.55, 2.7 + r * 3.55, 3.5, 3.5));
        break;
    }
    case IconId::FirstFrame: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(2.8, 3.8, 1.9, 8.4));
        painter.drawPolygon(QPolygonF{{12.8, 3.8}, {5.6, 8.0}, {12.8, 12.2}});
        break;
    }
    case IconId::PrevFrame: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF{{11.8, 3.8}, {4.4, 8.0}, {11.8, 12.2}});
        break;
    }
    case IconId::Play: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF{{4.4, 3.0}, {13.0, 8.0}, {4.4, 13.0}});
        break;
    }
    case IconId::Pause: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(4.0, 3.4, 2.7, 9.2));
        painter.drawRect(QRectF(9.3, 3.4, 2.7, 9.2));
        break;
    }
    case IconId::NextFrame: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF{{4.2, 3.8}, {11.6, 8.0}, {4.2, 12.2}});
        break;
    }
    case IconId::LastFrame: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF{{3.2, 3.8}, {10.4, 8.0}, {3.2, 12.2}});
        painter.drawRect(QRectF(11.3, 3.8, 1.9, 8.4));
        break;
    }
    case IconId::Loop: {
        painter.setPen(QPen(color, 1.45, Qt::SolidLine, Qt::RoundCap));
        painter.drawArc(QRectF(2.6, 3.6, 10.8, 8.8), 25 * 16, 290 * 16);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF{{13.6, 5.0}, {10.4, 5.0}, {12.8, 7.8}});
        break;
    }
    case IconId::AlignLeft: {
        painter.setPen(QPen(color, 1.3));
        painter.drawLine(QPointF(2.8, 2.0), QPointF(2.8, 14.0));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(4.8, 3.8, 8.4, 3.2));
        painter.drawRect(QRectF(4.8, 9.0, 5.4, 3.2));
        break;
    }
    case IconId::AlignCenterH: {
        painter.setPen(QPen(color, 1.3));
        painter.drawLine(QPointF(8.0, 2.0), QPointF(8.0, 14.0));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(3.0, 3.8, 10.0, 3.2));
        painter.drawRect(QRectF(4.8, 9.0, 6.4, 3.2));
        break;
    }
    case IconId::AlignRight: {
        painter.setPen(QPen(color, 1.3));
        painter.drawLine(QPointF(13.2, 2.0), QPointF(13.2, 14.0));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(2.8, 3.8, 8.4, 3.2));
        painter.drawRect(QRectF(5.8, 9.0, 5.4, 3.2));
        break;
    }
    case IconId::AlignTop: {
        painter.setPen(QPen(color, 1.3));
        painter.drawLine(QPointF(2.0, 2.8), QPointF(14.0, 2.8));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(3.8, 4.8, 3.2, 8.4));
        painter.drawRect(QRectF(9.0, 4.8, 3.2, 5.4));
        break;
    }
    case IconId::AlignCenterV: {
        painter.setPen(QPen(color, 1.3));
        painter.drawLine(QPointF(2.0, 8.0), QPointF(14.0, 8.0));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(3.8, 3.0, 3.2, 10.0));
        painter.drawRect(QRectF(9.0, 4.8, 3.2, 6.4));
        break;
    }
    case IconId::AlignBottom: {
        painter.setPen(QPen(color, 1.3));
        painter.drawLine(QPointF(2.0, 13.2), QPointF(14.0, 13.2));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(3.8, 2.8, 3.2, 8.4));
        painter.drawRect(QRectF(9.0, 5.8, 3.2, 5.4));
        break;
    }
    case IconId::DistributeH: {
        painter.setPen(QPen(color, 1.3));
        painter.drawLine(QPointF(2.5, 2.4), QPointF(2.5, 13.6));
        painter.drawLine(QPointF(13.5, 2.4), QPointF(13.5, 13.6));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(6.2, 4.2, 3.6, 7.6));
        break;
    }
    case IconId::DistributeV: {
        painter.setPen(QPen(color, 1.3));
        painter.drawLine(QPointF(2.4, 2.5), QPointF(13.6, 2.5));
        painter.drawLine(QPointF(2.4, 13.5), QPointF(13.6, 13.5));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRect(QRectF(4.2, 6.2, 7.6, 3.6));
        break;
    }
    case IconId::Hamburger: {
        painter.setPen(QPen(color, 1.35, Qt::SolidLine, Qt::FlatCap));
        painter.drawLine(QPointF(2.8, 4.5), QPointF(13.2, 4.5));
        painter.drawLine(QPointF(2.8, 8.0), QPointF(13.2, 8.0));
        painter.drawLine(QPointF(2.8, 11.5), QPointF(13.2, 11.5));
        break;
    }
    case IconId::Close: {
        painter.setPen(QPen(color, 1.4, Qt::SolidLine, Qt::RoundCap));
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
        painter.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap));
        painter.drawEllipse(QPointF(6.8, 6.8), 3.8, 3.8);
        painter.drawLine(QPointF(9.7, 9.7), QPointF(13.4, 13.4));
        break;
    }
    case IconId::Trash: {
        painter.setPen(thinStroke);
        painter.drawLine(QPointF(3.0, 4.4), QPointF(13.0, 4.4));
        painter.drawLine(QPointF(6.2, 2.8), QPointF(9.8, 2.8));
        painter.drawRect(QRectF(4.4, 4.4, 7.2, 8.6));
        painter.drawLine(QPointF(6.8, 6.4), QPointF(6.8, 11.2));
        painter.drawLine(QPointF(9.2, 6.4), QPointF(9.2, 11.2));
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
    for (qreal dpr : {1.0, 2.0}) {
        icon.addPixmap(renderPixmap(id, size, color, false, dpr), QIcon::Normal, QIcon::Off);
        icon.addPixmap(renderPixmap(id, size, activeColor, true, dpr), QIcon::Normal, QIcon::On);
        icon.addPixmap(renderPixmap(id, size, activeColor, true, dpr), QIcon::Active, QIcon::On);
        QColor disabled = color;
        disabled.setAlpha(95);
        icon.addPixmap(renderPixmap(id, size, disabled, false, dpr), QIcon::Disabled, QIcon::Off);
    }
    return icon;
}

} // namespace lunar::ui
