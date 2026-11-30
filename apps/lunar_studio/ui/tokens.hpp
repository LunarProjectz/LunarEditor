#pragma once

#include "lunar/core/scene.hpp"

#include <QColor>
#include <QFont>

namespace lunar::ui {

// After Effects 2026 Dark Neutral Palette (sampled directly from AE 2026 reference captures).
inline const QColor kBgWindow("#1d1d1d");        // 2-3px panel gutters & recessed outer frame
inline const QColor kBgPanel("#323232");         // Primary seamless AE panel & chrome surface
inline const QColor kBgRecessed("#282828");      // Inactive tabs & subtle recessed strips
inline const QColor kBgInput("#1e1e1e");         // Rounded search pills, active numeric edit wells
inline const QColor kBgTrackArea("#393939");     // Timeline work-area track canvas
inline const QColor kBgTrackOutside("#2e2e2e");  // Timeline outside work-area shading
inline const QColor kBgGraphCanvas("#3f3f3f");   // Graph editor active canvas
inline const QColor kBgRowEven("#323232");       // Alternating row background (even - AE seamless)
inline const QColor kBgRowOdd("#303030");        // Alternating row background (odd - ultra-subtle 2-step)
inline const QColor kBgRowSelected("#505050");   // Selected layer / item row highlight (AE #545454)
inline const QColor kBgPropRow("#313131");       // Expanded property child row
inline const QColor kBgHover("#3d3d3d");         // Subtle interactive hover state
inline const QColor kBgPressed("#222222");       // Active press state
inline const QColor kBgViewer("#0e0e0e");        // Comp viewer pure-dark matte surround

// Hairlines & Borders
inline const QColor kBorderPanel("#1d1d1d");
inline const QColor kBorderDivider("#262626");
inline const QColor kBorderControl("#464646");
inline const QColor kBorderSubtle("#3c3c3c");
inline const QColor kBorderGrid("#505050");
inline const QColor kBorderGridMinor("#464646");

// Interactive Accents
inline const QColor kAccentBlue("#629ef2");      // AE signature active blue (timecode, scrub values, active focus, CTI)
inline const QColor kAccentBlueBright("#7cb2ff");
inline const QColor kAccentBlueMuted("#3b5d8a");
inline const QColor kAccentBlueFill("#29476b");
inline const QColor kHandleYellow("#e8cf58");    // Graph editor Bezier tangent handles & knobs
inline const QColor kKeyframeSelected("#629ef2");
inline const QColor kKeyframeDefault("#c9c9c9");

// Typography
inline const QColor kTextPrimary("#e8e8e8");
inline const QColor kTextSecondary("#c6c6c6");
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
        return {QColor("#7c403a"), QColor("#965049"), QColor("#c95d53"), "Red"};
    case LayerKind::Null:
        return {QColor("#7d403b"), QColor("#98524c"), QColor("#d65147"), "Red"};
    case LayerKind::Adjustment:
        return {QColor("#8c7a60"), QColor("#a69376"), QColor("#bfa986"), "Sandstone"};
    case LayerKind::Precomp:
        return {QColor("#786d8f"), QColor("#9285ab"), QColor("#a293bd"), "Lavender"};
    case LayerKind::Text:
        return {QColor("#874e5f"), QColor("#a36275"), QColor("#c4788e"), "Rose"};
    case LayerKind::Shape:
        return {QColor("#4d7588"), QColor("#618fa6"), QColor("#73acc7"), "Cyan"};
    case LayerKind::Camera3D:
        return {QColor("#7b5a78"), QColor("#967192"), QColor("#b88eb3"), "Purple"};
    case LayerKind::Light3D:
        return {QColor("#8a7444"), QColor("#a68d56"), QColor("#cfb270"), "Yellow"};
    case LayerKind::Footage:
    default:
        return {QColor("#577882"), QColor("#6b919c"), QColor("#82aebc"), "Aqua"};
    }
}

// Assigns distinct authentic AE 2026 pastel labels across Solid layers in a comp while preserving kind-specific labels.
inline LayerLabelPalette layerLabelForLayer(LayerKind kind, int layerIndex)
{
    if (kind != LayerKind::Solid)
        return layerLabelForKind(kind);
    static const LayerLabelPalette kAePastelLabels[6] = {
        {QColor("#874e5f"), QColor("#a36275"), QColor("#c4788e"), "Rose"},
        {QColor("#4d7588"), QColor("#618fa6"), QColor("#73acc7"), "Cyan"},
        {QColor("#786d8f"), QColor("#9285ab"), QColor("#a293bd"), "Lavender"},
        {QColor("#577882"), QColor("#6b919c"), QColor("#82aebc"), "Aqua"},
        {QColor("#516b8c"), QColor("#6583a8"), QColor("#7ca0cc"), "Blue"},
        {QColor("#8c7a60"), QColor("#a69376"), QColor("#bfa986"), "Sandstone"},
    };
    const int idx = ((layerIndex % 6) + 6) % 6;
    return kAePastelLabels[idx];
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

// Compact AE 2026 Desktop Geometry Metrics (px)
inline constexpr int kRowHeight = 19;
inline constexpr int kHeaderHeight = 20;
inline constexpr int kTabHeight = 22;
inline constexpr int kToolbarHeight = 34;
inline constexpr int kViewerStripHeight = 24;
inline constexpr int kGraphToolbarHeight = 22;
inline constexpr int kTimelineFooterHeight = 22;
inline constexpr int kFontPx = 11;
inline constexpr int kSmallFontPx = 10;
inline constexpr int kTimecodeFontPx = 17;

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
    QFont font;
#endif
    font.setPixelSize(pixelSize);
    font.setWeight(weight);
    return font;
}

} // namespace lunar::ui
