#pragma once

#include <QColor>
#include <QIcon>
#include <QRectF>

class QPainter;

namespace lunar::ui {

enum class IconId {
    // Main toolbar tools
    Select,
    Hand,
    Zoom,
    Rotate,
    Camera,
    Anchor,
    ShapeRect,
    ShapeEllipse,
    ShapeStar,
    Pen,
    Text,
    Snap,

    // Timeline switches & indicators
    Eye,
    Audio,
    Solo,
    Lock,
    Shy,
    Collapse,
    QualityBest,
    QualityDraft,
    Fx,
    FrameBlend,
    MotionBlur,
    Adjustment,
    Layer3D,
    PickWhip,
    Stopwatch,
    KeyframeDiamond,
    GraphEditor,

    // Timeline footer & pane toggles
    SmallMountains,
    BigMountains,
    LayerSwitchesPane,
    TransferModesPane,
    InOutPane,

    // Layer / Asset types
    Comp,
    Folder,
    Solid,
    Null,
    Footage,

    // Graph Editor bottom toolbar
    GraphOptions,
    GraphType,
    RefGraph,
    FitSelected,
    FitAll,
    AutoZoom,
    SeparateDim,
    InterpHold,
    InterpLinear,
    InterpAutoBezier,
    EasyEase,
    EasyEaseIn,
    EasyEaseOut,
    Presets,

    // Viewer & Preview transport & Align
    SafeGuides,
    MaskPath,
    Snapshot,
    Roi,
    TransparencyGrid,
    FirstFrame,
    PrevFrame,
    Play,
    Pause,
    NextFrame,
    LastFrame,
    Loop,
    AlignLeft,
    AlignCenterH,
    AlignRight,
    AlignTop,
    AlignCenterV,
    AlignBottom,
    DistributeH,
    DistributeV,

    // Panel chrome
    Hamburger,
    Close,
    Maximize,
    Search,
    Trash,
    NewComp,
    NewFolder,
};

void drawIcon(QPainter& painter, IconId id, const QRectF& rect, const QColor& color, bool active = false);
QIcon makeIcon(IconId id, int size = 16, const QColor& color = QColor("#d0d0d0"),
               const QColor& activeColor = QColor("#629ef2"));

} // namespace lunar::ui
