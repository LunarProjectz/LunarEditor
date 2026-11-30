#include "theme.hpp"
#include "tokens.hpp"

#include <QPalette>
#include <QWidget>

namespace lunar::ui {

QString afterEffectsStylesheet()
{
#if defined(Q_OS_MACOS)
    const QString family = QStringLiteral("\".AppleSystemUIFont\", \"Helvetica Neue\"");
#elif defined(Q_OS_WIN)
    const QString family = QStringLiteral("\"Segoe UI\", sans-serif");
#else
    const QString family = QStringLiteral("sans-serif");
#endif
    return QStringLiteral(R"(
        * {
            outline: none;
        }
        QWidget {
            color: #d6d6d6;
            background: #323232;
            font-family: )") + family + QStringLiteral(R"(;
            font-size: 11px;
        }
        QMainWindow {
            background: #1d1d1d;
        }
        QMainWindow::separator {
            background: #1d1d1d;
            width: 3px;
            height: 3px;
        }
        QMainWindow::separator:hover {
            background: #4b77b8;
        }

        /* Menu Bar & Menus (non-macOS fallback + popups) */
        QMenuBar {
            background: #2b2b2b;
            color: #d6d6d6;
            border-bottom: 1px solid #1d1d1d;
            padding: 0 4px;
            min-height: 21px;
        }
        QMenuBar::item {
            padding: 3px 8px;
            background: transparent;
        }
        QMenuBar::item:selected {
            background: #3d3d3d;
            color: #ffffff;
        }
        QMenu {
            background: #2b2b2b;
            border: 1px solid #161616;
            padding: 3px 0;
            color: #e2e2e2;
        }
        QMenu::item {
            padding: 4px 24px 4px 18px;
            background: transparent;
        }
        QMenu::item:selected {
            background: #3a6db8;
            color: #ffffff;
        }
        QMenu::item:disabled {
            color: #6b6b6b;
        }
        QMenu::separator {
            height: 1px;
            background: #3e3e3e;
            margin: 3px 6px;
        }
        QMenu::indicator {
            width: 11px;
            height: 11px;
            left: 5px;
        }

        /* Main AE 2026 Application Toolbar (32px strip + 2px #1d1d1d gutter) */
        QToolBar {
            background: #323232;
            border: 0;
            border-bottom: 2px solid #1d1d1d;
            spacing: 0px;
            padding: 0px;
        }
        QToolBar::separator {
            width: 1px;
            background: #464646;
            margin: 6px 5px;
        }
        QToolButton {
            background: transparent;
            color: #cfcfcf;
            border: 1px solid transparent;
            border-radius: 3px;
            padding: 2px 4px;
            min-height: 18px;
        }
        QToolButton:hover {
            background: #3e3e3e;
            color: #ffffff;
        }
        QToolButton:pressed {
            background: #202020;
        }
        QToolButton:checked {
            background: #1f1f1f;
            border-color: #2c2c2c;
            color: #629ef2;
        }
        QToolButton:disabled {
            color: #636363;
        }
        QToolButton::menu-indicator {
            width: 6px;
            height: 6px;
            subcontrol-position: bottom right;
            subcontrol-origin: padding;
            right: 2px;
            bottom: 2px;
        }
        QToolButton[aeTool="true"] {
            padding: 0px;
            border: 1px solid transparent;
            border-radius: 4px;
            background: transparent;
        }
        QToolButton[aeTool="true"]:hover {
            background: #424242;
            border-color: #4c4c4c;
        }
        QToolButton[aeTool="true"]:checked {
            background: #2561dc;
            border: 1px solid #3570eb;
            color: #ffffff;
        }
        QToolButton[aeTool="true"]::menu-indicator {
            image: none;
            width: 0px;
            height: 0px;
        }
        QToolButton[workspaceTab="true"] {
            background: transparent;
            border: 0;
            border-bottom: 2px solid transparent;
            border-radius: 0;
            padding: 0px 8px;
            color: #b4b4b4;
            font-size: 11px;
        }
        QToolButton[workspaceTab="true"]:hover {
            color: #f0f0f0;
        }
        QToolButton[workspaceTab="true"]:checked {
            color: #629ef2;
            border-bottom: 2px solid #629ef2;
            background: transparent;
        }
        QToolButton[aeFlat="true"] {
            border: 0;
            border-radius: 2px;
            padding: 1px 4px;
            min-height: 16px;
            background: transparent;
        }
        QToolButton[aeFlat="true"]:hover {
            background: #3e3e3e;
        }
        QToolButton[aeFlat="true"]:checked {
            background: #222222;
            color: #629ef2;
        }
        QToolButton[aeLink="true"] {
            background: transparent;
            border: 0;
            color: #629ef2;
            padding: 0 3px;
            min-height: 15px;
        }
        QToolButton[aeLink="true"]:hover {
            color: #88b8ff;
            text-decoration: underline;
        }

        /* Subtle AE Viewer RGB/A Channel Micro-Pills */
        QToolButton[channel="r"],
        QToolButton[channel="g"],
        QToolButton[channel="b"],
        QToolButton[channel="a"] {
            min-width: 14px;
            max-width: 16px;
            min-height: 15px;
            max-height: 16px;
            padding: 0;
            font-size: 9px;
            font-weight: 600;
            border: 1px solid #3c3c3c;
            border-radius: 2px;
            background: #292929;
            color: #6c6c6c;
        }
        QToolButton[channel="r"]:checked {
            background: #3c2a2a;
            border-color: #7c4646;
            color: #e58383;
        }
        QToolButton[channel="g"]:checked {
            background: #28382c;
            border-color: #467852;
            color: #7fd493;
        }
        QToolButton[channel="b"]:checked {
            background: #263345;
            border-color: #466a9c;
            color: #7eb4f5;
        }
        QToolButton[channel="a"]:checked {
            background: #3d3d3d;
            border-color: #707070;
            color: #e4e4e4;
        }

        /* Push Buttons */
        QPushButton {
            background: #3c3c3c;
            color: #e0e0e0;
            border: 1px solid #4d4d4d;
            border-radius: 2px;
            padding: 2px 8px;
            min-height: 17px;
        }
        QPushButton:hover {
            background: #474747;
            border-color: #5e5e5e;
        }
        QPushButton:pressed {
            background: #262626;
        }
        QPushButton:disabled {
            color: #636363;
            background: #2d2d2d;
            border-color: #3a3a3a;
        }

        /* Dock Widgets & Seamless AE 2026 Panel Tabs (NO blue top stripes on every dock!) */
        QDockWidget {
            background: #323232;
            border: 1px solid #222222;
            titlebar-close-icon: none;
            titlebar-normal-icon: none;
        }
        QDockWidget[focusedPanel="true"] {
            border: 1px solid #629ef2;
        }
        QDockWidget::title {
            background: #323232;
            color: #d6d6d6;
            padding: 4px 8px;
            text-align: left;
            font-weight: 500;
        }
        QTabBar {
            background: #282828;
            border-bottom: 1px solid #232323;
            qproperty-drawBase: 0;
        }
        QTabBar::tab {
            background: #282828;
            color: #969696;
            padding: 4px 11px 4px 10px;
            border: 0;
            border-right: 1px solid #222222;
            min-height: 15px;
        }
        QTabBar::tab:hover {
            color: #e0e0e0;
            background: #2e2e2e;
        }
        QTabBar::tab:selected {
            background: #323232;
            color: #eaeaea;
            font-weight: 500;
        }

        /* Trees & Lists (Seamless #323232 Project, Effects & Presets, Effect Controls) */
        QTreeWidget, QTreeView, QListWidget {
            border: 0;
            background: #323232;
            alternate-background-color: #303030;
            color: #dcdcdc;
            selection-background-color: #4c4c4c;
            selection-color: #ffffff;
            show-decoration-selected: 1;
        }
        QTreeWidget::item, QTreeView::item {
            min-height: 19px;
            height: 19px;
            padding: 0 2px;
            border: 0;
        }
        QTreeWidget::item:hover, QTreeView::item:hover {
            background: #3a3a3a;
        }
        QTreeWidget::item:selected, QTreeView::item:selected {
            background: #4c4c4c;
            color: #ffffff;
        }
        QHeaderView {
            background: #323232;
            border: 0;
        }
        QHeaderView::section {
            background: #323232;
            color: #a8a8a8;
            border: 0;
            border-right: 1px solid #262626;
            border-bottom: 1px solid #232323;
            padding: 2px 6px;
            min-height: 17px;
            font-size: 10px;
            font-weight: 500;
        }

        /* Inputs, Pill Search Boxes, Flat AE Combos, Borderless Blue Scrubbable Numbers */
        QLineEdit {
            background: #1e1e1e;
            color: #ebebeb;
            border: 1px solid #3f3f3f;
            border-radius: 3px;
            padding: 1px 7px;
            min-height: 18px;
            selection-background-color: #3a6db8;
        }
        QLineEdit[aeSearch="true"] {
            border-radius: 9px;
            padding: 1px 8px;
            background: #1e1e1e;
            border: 1px solid #404040;
        }
        QLineEdit:focus {
            border-color: #629ef2;
        }
        QComboBox {
            background: #282828;
            color: #dcdcdc;
            border: 1px solid #424242;
            border-radius: 2px;
            padding: 1px 16px 1px 6px;
            min-height: 17px;
        }
        QComboBox[aeFlat="true"] {
            background: transparent;
            border: 1px solid transparent;
            color: #d6d6d6;
        }
        QComboBox[aeFlat="true"]:hover {
            background: #3c3c3c;
            border-color: #4a4a4a;
        }
        QComboBox:hover {
            background: #2f2f2f;
            border-color: #525252;
        }
        QComboBox:focus {
            border-color: #629ef2;
        }
        QComboBox::drop-down {
            subcontrol-origin: padding;
            subcontrol-position: top right;
            width: 14px;
            border-left: 0;
        }
        QComboBox QAbstractItemView {
            background: #262626;
            border: 1px solid #161616;
            color: #ebebeb;
            selection-background-color: #3a6db8;
            selection-color: #ffffff;
        }
        QDoubleSpinBox, QSpinBox {
            background: transparent;
            color: #629ef2;
            border: 1px solid transparent;
            border-radius: 2px;
            padding: 0 3px;
            min-height: 16px;
        }
        QDoubleSpinBox:hover, QSpinBox:hover {
            background: #292929;
            border-color: #454545;
            color: #82b4ff;
        }
        QDoubleSpinBox:focus, QSpinBox:focus {
            background: #1d1d1d;
            border-color: #629ef2;
            color: #ebebeb;
        }
        QDoubleSpinBox QLineEdit, QSpinBox QLineEdit {
            background: transparent;
            border: 0;
            padding: 0;
            color: inherit;
        }

        /* CheckBoxes & Sliders */
        QCheckBox {
            spacing: 5px;
            color: #cfcfcf;
            background: transparent;
        }
        QCheckBox::indicator {
            width: 11px;
            height: 11px;
            border: 1px solid #5a5a5a;
            border-radius: 2px;
            background: #222222;
        }
        QCheckBox::indicator:hover {
            border-color: #858585;
        }
        QCheckBox::indicator:checked {
            background: #629ef2;
            border-color: #629ef2;
        }
        QSlider::groove:horizontal {
            height: 2px;
            background: #555555;
            border-radius: 1px;
        }
        QSlider::sub-page:horizontal {
            background: #629ef2;
            border-radius: 1px;
        }
        QSlider::handle:horizontal {
            width: 10px;
            height: 10px;
            margin: -4px 0;
            background: #cfcfcf;
            border: 1px solid #1d1d1d;
            border-radius: 5px;
        }
        QSlider::handle:horizontal:hover {
            background: #ffffff;
            border-color: #629ef2;
        }

        /* Compact Flat Scrollbars */
        QScrollBar:vertical {
            background: #2c2c2c;
            width: 9px;
            margin: 0;
            border-left: 1px solid #242424;
        }
        QScrollBar::handle:vertical {
            background: #505050;
            min-height: 24px;
            margin: 1px;
            border-radius: 3px;
        }
        QScrollBar::handle:vertical:hover {
            background: #6a6a6a;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
            height: 0;
            background: none;
        }
        QScrollBar:horizontal {
            background: #2c2c2c;
            height: 9px;
            margin: 0;
            border-top: 1px solid #242424;
        }
        QScrollBar::handle:horizontal {
            background: #505050;
            min-width: 24px;
            margin: 1px;
            border-radius: 3px;
        }
        QScrollBar::handle:horizontal:hover {
            background: #6a6a6a;
        }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal,
        QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
            width: 0;
            background: none;
        }

        /* Semantic Labels */
        QLabel {
            background: transparent;
            color: #d6d6d6;
        }
        QLabel[role="heading"] {
            color: #eaeaea;
            font-weight: 500;
        }
        QLabel[role="muted"] {
            color: #969696;
        }
        QLabel[role="accent"] {
            color: #629ef2;
            font-weight: 500;
        }
        QLabel[role="section"] {
            color: #bcbcbc;
            font-weight: 600;
            font-size: 10px;
        }

        /* Seamless #323232 Viewer Control Strip & Panel Footers */
        QWidget[strip="true"] {
            background: #323232;
            border-top: 1px solid #242424;
        }
        QWidget[topStrip="true"] {
            background: #323232;
            border-bottom: 1px solid #242424;
        }

        QToolTip {
            background: #222222;
            color: #ebebeb;
            border: 1px solid #484848;
            padding: 3px 6px;
            font-size: 11px;
        }
    )");
}

void applyAfterEffectsTheme(QWidget& window)
{
    QPalette pal = window.palette();
    pal.setColor(QPalette::Window, kBgPanel);
    pal.setColor(QPalette::WindowText, kTextPrimary);
    pal.setColor(QPalette::Base, kBgInput);
    pal.setColor(QPalette::AlternateBase, kBgRowOdd);
    pal.setColor(QPalette::ToolTipBase, kBgRecessed);
    pal.setColor(QPalette::ToolTipText, kTextPrimary);
    pal.setColor(QPalette::Text, kTextPrimary);
    pal.setColor(QPalette::Button, kBgRecessed);
    pal.setColor(QPalette::ButtonText, kTextPrimary);
    pal.setColor(QPalette::Highlight, kAccentBlueFill);
    pal.setColor(QPalette::HighlightedText, kTextPrimary);
    window.setPalette(pal);
    window.setStyleSheet(afterEffectsStylesheet());
}

} // namespace lunar::ui
