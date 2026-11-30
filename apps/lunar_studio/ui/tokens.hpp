#pragma once

#include "lunar/core/scene.hpp"

#include <QColor>
#include <QFont>

namespace lunar::ui {

// After Effects 2026 Dark Neutral Palette (sampled directly from reference screenshots).
inline const QColor kBgWindow("#1d1d1d");        // Recessed gutters, panel separators, outer chrome
inline const QColor kBgPanel("#323232");         // Primary flat panel background
inline const QColor kBgRecessed("#262626");      // Header bars, inactive tabs, control strips, input wells
inline const QColor kBgInput("#1d1d1d");         // Search boxes, numeric wells, dropdown fields
inline const QColor kBgTrackArea("#393939");     // Timeline work-area track canvas
inline const QColor kBgTrackOutside("#2e2e2e");  // Timeline outside work-area shading
inline const QColor kBgGraphCanvas("#3f3f3f");   // Graph editor active canvas
inline const QColor kBgRowEven("#323232");       // Alternating row background (even)
inline const QColor kBgRowOdd("#2d2d2d");        // Alternating row background (odd)
inline const QColor kBgRowSelected("#434343");   // Selected layer / item row highlight
inline const QColor kBgPropRow("#2b2b2b");       // Expanded property child row
inline const QColor kBgHover("#3d3d3d");         // Subtle interactive hover state
inline const QColor kBgPressed("#222222");       // Active press state
inline const QColor kBgViewer("#1d1d1d");        // Comp viewer surround

// Hairlines & Borders
inline const QColor kBorderPanel("#1d1d1d");
inline const QColor kBorderDivider("#262626");
inline const QColor kBorderControl("#484848");
inline const QColor kBorderSubtle("#3c3c3c");
inline const QColor kBorderGrid("#505050");
inline const QColor kBorderGridMinor("#454545");

// Interactive Accents
inline const QColor kAccentBlue("#629ef2");      // AE signature active blue (timecode, scrub values, active tab bar, CTI)
inline const QColor kAccentBlueBright("#7cb2ff");
inline const QColor kAccentBlueMuted("#3b5d8a");
inline const QColor kAccentBlueFill("#29476b");
inline const QColor kHandleYellow("#e8cf58");    // Graph editor Bezier tangent handles & knobs
inline const QColor kKeyframeSelected("#629ef2");
inline const QColor kKeyframeDefault("#c9c9c9");

// Typography
inline const QColor kTextPrimary("#ebebeb");
inline const QColor kTextSecondary("#c8c8c8");
inline const QColor kTextMuted("#909090");
inline const QColor kTextDisabled("#636363");

// Multidimensional RGB Axis Colors (Position / Scale / Anchor / Value Graph)
inline const QColor kAxisX("#e05252");           // Red   (X)
inline const QColor kAxisY("#67c967");           // Green (Y)
inline const QColor kAxisZ("#5a9cf5");           // Blue  (Z)
inline const QColor kAxisW("#d18ee2");           // Alpha / W
inline const QColor kCurveScalar("#dcdcdc");     // Scalar value curve
inline const QColor kCurveSpeed("#78cf78");      // Speed curve (matching ref0_graph1 green speed curve)
inline const QColor kCurveRef("#787878");        // Ghost reference graph curve

// Classic AE Layer Label Colors (bar fill & crisp swatch)
struct LayerLabelPalette {
    QColor bar;
    QColor barSelected;
    QColor swatch;
    const char* name;
};

inline LayerLabelPalette layerLabelForKind(LayerKind kind)
{
    switch (kind) {
    case LayerKind::Solid:
        return {QColor("#7f3a33"), QColor("#994941"), QColor("#c45b50"), "Red"};
    case LayerKind::Null:
        return {QColor("#7f3a33"), QColor("#994941"), QColor("#d94c42"), "Red"};
    case LayerKind::Adjustment:
        return {QColor("#7d6e54"), QColor("#968466"), QColor("#b8a178"), "Sandstone"};
    case LayerKind::Precomp:
        return {QColor("#695b48"), QColor("#82715a"), QColor("#a89376"), "Sandstone"};
    case LayerKind::Text:
        return {QColor("#7a4452"), QColor("#945566"), QColor("#bf6e82"), "Rose"};
    case LayerKind::Shape:
        return {QColor("#436a7a"), QColor("#548396"), QColor("#6ba4bd"), "Cyan"};
    case LayerKind::Camera3D:
        return {QColor("#70506b"), QColor("#8a6484"), QColor("#b384ab"), "Lavender"};
    case LayerKind::Light3D:
        return {QColor("#7d6a3d"), QColor("#99824c"), QColor("#c9ad63"), "Yellow"};
    case LayerKind::Footage:
    default:
        return {QColor("#4e6a73"), QColor("#61838e"), QColor("#7ea9b8"), "Aqua"};
    }
}

inline QColor axisColor(std::size_t component)
{
    switch (component) {
    case 0: return kAxisX;
    case 1: return kAxisY;
    case 2: return kAxisZ;
    default: return kAxisW;
    }
}

// Compact AE Desktop Geometry Metrics (px)
inline constexpr int kRowHeight = 19;
inline constexpr int kHeaderHeight = 20;
inline constexpr int kTabHeight = 22;
inline constexpr int kToolbarHeight = 28;
inline constexpr int kViewerStripHeight = 24;
inline constexpr int kGraphToolbarHeight = 22;
inline constexpr int kTimelineFooterHeight = 20;
inline constexpr int kFontPx = 11;
inline constexpr int kSmallFontPx = 10;
inline constexpr int kTimecodeFontPx = 14;

inline QFont uiFont(int pixelSize = kFontPx, QFont::Weight weight = QFont::Normal)
{
#if defined(Q_OS_MACOS)
    QFont font(QStringLiteral(".AppleSystemUIFont"));
#elif defined(Q_OS_WIN)
    QFont font(QStringLiteral("Segoe UI"));
#else
    QFont font;
#endif
    font.setPixelSize(pixelSize);
    font.setWeight(weight);
    return font;
}

inline QFont monoFont(int pixelSize = kFontPx, QFont::Weight weight = QFont::Normal)
{
#if defined(Q_OS_MACOS)
    QFont font(QStringLiteral("Menlo"));
#elif defined(Q_OS_WIN)
    QFont font(QStringLiteral("Consolas"));
#else
    QFont font(QStringLiteral("Monospace"));
#endif
    font.setPixelSize(pixelSize);
    font.setWeight(weight);
    return font;
}

} // namespace lunar::ui
