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
            background: #629ef2;
        }

        /* Menu Bar & Menus */
        QMenuBar {
            background: #262626;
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

        /* Main Icon Toolbar */
        QToolBar {
            background: #323232;
            border: 0;
            border-bottom: 2px solid #1d1d1d;
            spacing: 1px;
            padding: 2px 6px;
            min-height: 28px;
            max-height: 30px;
        }
        QToolBar::separator {
            width: 1px;
            background: #484848;
            margin: 4px 5px;
        }
        QToolButton {
            background: transparent;
            color: #d4d4d4;
            border: 1px solid transparent;
            border-radius: 2px;
            padding: 2px 5px;
            min-height: 18px;
        }
        QToolButton:hover {
            background: #3f3f3f;
            border-color: #4d4d4d;
            color: #ffffff;
        }
        QToolButton:pressed {
            background: #222222;
            border-color: #3d3d3d;
        }
        QToolButton:checked {
            background: #222222;
            border-color: #629ef2;
            color: #629ef2;
        }
        QToolButton:disabled {
            color: #636363;
        }
        QToolButton::menu-indicator {
            width: 7px;
            height: 7px;
            subcontrol-position: bottom right;
            subcontrol-origin: padding;
            right: 1px;
            bottom: 1px;
        }
        QToolButton[aeTool="true"] {
            padding: 2px;
            min-width: 22px;
            max-width: 26px;
            min-height: 22px;
            max-height: 22px;
        }
        QToolButton[aeTool="true"]:checked {
            background: #232323;
            border: 1px solid #629ef2;
        }
        QToolButton[workspaceTab="true"] {
            background: transparent;
            border: 0;
            border-bottom: 2px solid transparent;
            border-radius: 0;
            padding: 3px 7px 2px 7px;
            color: #b2b2b2;
            font-size: 11px;
        }
        QToolButton[workspaceTab="true"]:hover {
            color: #ebebeb;
            background: #3a3a3a;
        }
        QToolButton[workspaceTab="true"]:checked {
            color: #629ef2;
            border-bottom: 2px solid #629ef2;
            background: transparent;
        }
        QToolButton[aeFlat="true"] {
            border: 1px solid transparent;
            padding: 1px 4px;
            min-height: 16px;
            background: transparent;
        }
        QToolButton[aeFlat="true"]:hover {
            background: #3d3d3d;
            border-color: #4a4a4a;
        }
        QToolButton[aeFlat="true"]:checked {
            background: #242424;
            border-color: #629ef2;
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

        /* Viewer RGB/A Channel buttons */
        QToolButton[channel="r"],
        QToolButton[channel="g"],
        QToolButton[channel="b"],
        QToolButton[channel="a"] {
            min-width: 16px;
            max-width: 20px;
            min-height: 16px;
            max-height: 18px;
            padding: 0 2px;
            font-size: 10px;
            font-weight: 600;
            border: 1px solid #444444;
            background: #262626;
            color: #808080;
        }
        QToolButton[channel="r"]:checked {
            background: #5c2828;
            border-color: #d95b5b;
            color: #ffcccc;
        }
        QToolButton[channel="g"]:checked {
            background: #265231;
            border-color: #62c478;
            color: #d4ffe0;
        }
        QToolButton[channel="b"]:checked {
            background: #264266;
            border-color: #629ef2;
            color: #d6e8ff;
        }
        QToolButton[channel="a"]:checked {
            background: #484848;
            border-color: #c8c8c8;
            color: #ffffff;
        }

        /* Push Buttons */
        QPushButton {
            background: #3c3c3c;
            color: #e0e0e0;
            border: 1px solid #4e4e4e;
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

        /* Dock Widgets & AE Panel Tabs */
        QDockWidget {
            background: #323232;
            border: 1px solid #1d1d1d;
            titlebar-close-icon: none;
            titlebar-normal-icon: none;
        }
        QDockWidget::title {
            background: #262626;
            color: #c8c8c8;
            padding: 4px 8px;
            border-bottom: 1px solid #1d1d1d;
            text-align: left;
            font-weight: 500;
        }
        QWidget[dockTitleBar="true"] {
            background: #262626;
            border-bottom: 1px solid #1d1d1d;
            min-height: 22px;
            max-height: 22px;
        }
        QWidget[dockTitleBar="true"][activeDock="true"] {
            border-top: 2px solid #629ef2;
            background: #323232;
        }
        QTabBar {
            background: #262626;
            border-bottom: 1px solid #1d1d1d;
            qproperty-drawBase: 0;
        }
        QTabBar::tab {
            background: #262626;
            color: #9a9a9a;
            padding: 4px 10px 3px 10px;
            border: 0;
            border-right: 1px solid #1d1d1d;
            border-top: 2px solid transparent;
            min-height: 15px;
        }
        QTabBar::tab:hover {
            color: #e0e0e0;
            background: #2c2c2c;
        }
        QTabBar::tab:selected {
            background: #323232;
            color: #ebebeb;
            border-top: 2px solid #629ef2;
            font-weight: 500;
        }

        /* Trees & Lists (Project, Effects & Presets, Effect Controls) */
        QTreeWidget, QTreeView, QListWidget {
            border: 0;
            background: #323232;
            alternate-background-color: #2d2d2d;
            color: #d8d8d8;
            selection-background-color: #434343;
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
            background: #434343;
            color: #ffffff;
        }
        QHeaderView {
            background: #2b2b2b;
            border: 0;
        }
        QHeaderView::section {
            background: #2b2b2b;
            color: #a8a8a8;
            border: 0;
            border-right: 1px solid #1f1f1f;
            border-bottom: 1px solid #1d1d1d;
            padding: 2px 6px;
            min-height: 17px;
            font-size: 10px;
            font-weight: 500;
        }

        /* Inputs, Combos, Scrubbable Spinboxes */
        QLineEdit {
            background: #1d1d1d;
            color: #ebebeb;
            border: 1px solid #444444;
            border-radius: 2px;
            padding: 1px 6px;
            min-height: 18px;
            selection-background-color: #3a6db8;
        }
        QLineEdit:focus {
            border-color: #629ef2;
        }
        QComboBox {
            background: #262626;
            color: #dcdcdc;
            border: 1px solid #454545;
            border-radius: 2px;
            padding: 1px 16px 1px 6px;
            min-height: 16px;
        }
        QComboBox:hover {
            background: #2d2d2d;
            border-color: #575757;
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
            background: #262626;
            border-color: #484848;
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
            color: #cccccc;
            background: transparent;
        }
        QCheckBox::indicator {
            width: 12px;
            height: 12px;
            border: 1px solid #585858;
            border-radius: 2px;
            background: #1d1d1d;
        }
        QCheckBox::indicator:hover {
            border-color: #808080;
        }
        QCheckBox::indicator:checked {
            background: #629ef2;
            border-color: #629ef2;
        }
        QSlider::groove:horizontal {
            height: 3px;
            background: #1d1d1d;
            border-radius: 1px;
        }
        QSlider::sub-page:horizontal {
            background: #629ef2;
            border-radius: 1px;
        }
        QSlider::handle:horizontal {
            width: 9px;
            height: 9px;
            margin: -3px 0;
            background: #c8c8c8;
            border: 1px solid #1d1d1d;
            border-radius: 4px;
        }
        QSlider::handle:horizontal:hover {
            background: #ffffff;
            border-color: #629ef2;
        }

        /* Compact Flat Scrollbars */
        QScrollBar:vertical {
            background: #262626;
            width: 10px;
            margin: 0;
            border-left: 1px solid #1d1d1d;
        }
        QScrollBar::handle:vertical {
            background: #4e4e4e;
            min-height: 24px;
            margin: 1px;
            border-radius: 3px;
        }
        QScrollBar::handle:vertical:hover {
            background: #686868;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
            height: 0;
            background: none;
        }
        QScrollBar:horizontal {
            background: #262626;
            height: 10px;
            margin: 0;
            border-top: 1px solid #1d1d1d;
        }
        QScrollBar::handle:horizontal {
            background: #4e4e4e;
            min-width: 24px;
            margin: 1px;
            border-radius: 3px;
        }
        QScrollBar::handle:horizontal:hover {
            background: #686868;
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
        QLabel[role="muted"] {
            color: #909090;
        }
        QLabel[role="accent"] {
            color: #629ef2;
            font-weight: 500;
        }
        QLabel[role="section"] {
            color: #b4b4b4;
            font-weight: 600;
            font-size: 10px;
        }

        /* Viewer Control Strip & Panel Footers */
        QWidget[strip="true"] {
            background: #262626;
            border-top: 1px solid #1d1d1d;
        }
        QWidget[topStrip="true"] {
            background: #262626;
            border-bottom: 1px solid #1d1d1d;
        }

        /* Status Bar */
        QStatusBar {
            background: #262626;
            border-top: 1px solid #1d1d1d;
            color: #989898;
            min-height: 19px;
            max-height: 20px;
        }
        QStatusBar::item {
            border: 0;
        }
        QStatusBar QLabel {
            padding: 0 8px;
            font-size: 10px;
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
