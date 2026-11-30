#include "workspace.hpp"
#include "../widgets/widgets.hpp"

#include <QAction>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QVBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QStatusBar>
#include <QToolBar>
#include <QTreeWidget>

#include <memory>

namespace {

constexpr auto style = R"(
    QWidget { color: #e2e8ee; background: #20242c; font: 13px "Avenir Next"; }
    QMainWindow { background: #11141a; }
    QMainWindow::separator { background: #11141a; width: 5px; height: 5px; }
    QMainWindow::separator:hover { background: #4b8281; }
    QMenuBar, QToolBar, QStatusBar { background: #191c23; }
    QMenuBar { padding: 3px 7px; }
    QMenuBar::item { padding: 5px 11px; background: transparent; }
    QMenu::item { padding: 6px 24px 6px 14px; }
    QMenuBar::item:selected, QMenu::item:selected { background: #30484c; }
    QToolBar { spacing: 6px; border: 0; border-top: 1px solid #303640; padding: 6px 10px; }
    QToolBar::separator { width: 1px; background: #353b45; margin: 4px; }
    QToolButton { padding: 5px 10px; border: 1px solid transparent; border-radius: 3px; }
    QToolButton:hover { background: #2e3942; border-color: #435760; }
    QToolButton:pressed { background: #355258; }
    QDockWidget::title { background: #252a33; padding: 8px 10px; border-bottom: 1px solid #353b45; }
    QTabBar::tab { background: #1a1e25; color: #aeb9c8; padding: 7px 12px; border-bottom: 2px solid #303640; }
    QTabBar::tab:selected { background: #262d36; color: #e8f4f6; border-bottom-color: #85e0d3; }
    QTreeWidget { border: 0; background: #1e222a; alternate-background-color: #21262f; outline: none; }
    QTreeWidget::item { min-height: 29px; }
    QTreeWidget::item:selected { background: #30484e; color: #e6f6f7; }
    QHeaderView::section { background: #222731; color: #aeb9c8; border: 0;
                           border-bottom: 1px solid #343b45; padding: 6px 8px; }
    QComboBox, QLineEdit { background: #171b22; border: 1px solid #3a434f; border-radius: 4px;
                          padding: 4px 8px; min-height: 18px; }
    QComboBox { padding-right: 21px; }
    QComboBox QAbstractItemView { background: #252a33; selection-background-color: #30484c; }
    QComboBox:focus, QLineEdit:focus, QToolButton:focus, QCheckBox:focus {
        border: 1px solid #85e0d3;
    }
    QLabel[role="muted"] { color: #aeb9c8; }
    QLabel[role="accent"] { color: #85e0d3; font-weight: 600; }
    QStatusBar::item { border: 0; }
    QStatusBar QLabel { background: transparent; padding: 0 10px; }
)";

QLabel* label(const QString& text, const char* role)
{
    auto* result = new QLabel(text);
    result->setProperty("role", role);
    return result;
}

QWidget* projectPanel()
{
    auto* panel = new QWidget;
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 8);
    auto* tree = new QTreeWidget;
    tree->setAccessibleName("Project assets");
    tree->setHeaderLabels({"Name", "Type"});
    tree->setColumnWidth(0, 163);
    tree->setAlternatingRowColors(true);
    auto* comp = new QTreeWidgetItem(tree, {"Penumbra", "Composition"});
    auto* precomps = new QTreeWidgetItem(tree, {"Precomps", "Folder"});
    new QTreeWidgetItem(precomps, {"Eclipse Rig", "Composition"});
    auto* artwork = new QTreeWidgetItem(tree, {"Artwork", "Folder"});
    new QTreeWidgetItem(artwork, {"Lunar Disc", "Shape"});
    new QTreeWidgetItem(artwork, {"Star Field", "Shape"});
    tree->expandAll();
    tree->setCurrentItem(comp);
    layout->addWidget(tree, 1);
    auto* footer = label("  2 compositions  /  2 artwork items", "muted");
    layout->addWidget(footer);
    return panel;
}

QWidget* controlsPanel()
{
    auto* panel = new QWidget;
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(13, 12, 13, 12);
    layout->addWidget(label("Eclipse Rim", "accent"));
    auto* tree = new QTreeWidget;
    tree->setAccessibleName("Demo effect parameters");
    tree->setHeaderLabels({"Parameter", "Value"});
    tree->setColumnWidth(0, 150);
    auto* glow = new QTreeWidgetItem(tree, {"Deep Glow", "On"});
    new QTreeWidgetItem(glow, {"Radius", "48 px"});
    new QTreeWidgetItem(glow, {"Intensity", "1.25"});
    new QTreeWidgetItem(glow, {"Threshold", "0.64"});
    glow->setExpanded(true);
    layout->addWidget(tree);
    return panel;
}

QWidget* effectsPanel(QLineEdit*& search)
{
    auto* panel = new QWidget;
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(9, 9, 9, 8);
    layout->setSpacing(8);
    search = new QLineEdit;
    search->setAccessibleName("Search effects and presets");
    search->setPlaceholderText("Search effects and presets");
    search->setClearButtonEnabled(true);
    layout->addWidget(search);
    auto* tree = new QTreeWidget;
    tree->setAccessibleName("Demo effects and presets");
    tree->setHeaderHidden(true);
    tree->setAlternatingRowColors(true);
    const auto category = [tree](const QString& title, const QStringList& entries, bool expanded) {
        auto* group = new QTreeWidgetItem(tree, {title});
        group->setForeground(0, QColor("#c2d2de"));
        for (const QString& entry : entries)
            new QTreeWidgetItem(group, {entry});
        group->setExpanded(expanded);
    };
    category("Blur & Sharpen", {"Blur Mo Curves", "Unsharp Mask"}, true);
    category("Color Correction", {"Brightness & Contrast", "Curves", "Hue / Saturation"}, true);
    category("Distort", {"Motion Tile", "Ripple Dissolve", "Turbulent Displace"}, false);
    category("Layer Styles", {"Bevel Alpha", "Drop Shadow"}, false);
    category("Stylize", {"Deep Glow", "Edge Rays", "Texture Folded"}, true);
    layout->addWidget(tree, 1);
    QObject::connect(search, &QLineEdit::textChanged, tree, [tree](const QString& query) {
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            auto* group = tree->topLevelItem(i);
            bool found = false;
            for (int j = 0; j < group->childCount(); ++j) {
                auto* item = group->child(j);
                const bool match = group->text(0).contains(query, Qt::CaseInsensitive)
                    || item->text(0).contains(query, Qt::CaseInsensitive);
                item->setHidden(!match);
                found |= match;
            }
            group->setHidden(!found);
            group->setExpanded(!query.isEmpty() ? found : i < 2 || i == 4);
        }
    });
    return panel;
}

QDockWidget* dock(QMainWindow& window, const QString& title, QWidget* widget, Qt::DockWidgetArea area)
{
    auto* result = new QDockWidget(title, &window);
    result->setObjectName(title);
    result->setWidget(widget);
    window.addDockWidget(area, result);
    return result;
}

void addShortcuts(QMainWindow& window, QMenu& menu, QWidget* viewer, QWidget* timeline)
{
    struct Binding {
        const char* title;
        const char* sequence;
    };
    const Binding bindings[] = {
        {"Position", "P"}, {"Scale", "S"}, {"Rotation", "R"}, {"Opacity", "T"},
        {"Anchor Point", "A"}, {"Keyframes", "U"}, {"Masks", "M"}, {"Effects", "E"},
        {"Easy Ease", "F9"}, {"Play / Pause", "Space"}, {"Set Work Area Start", "B"},
        {"Set Work Area End", "N"}, {"Split Layer", "Ctrl+Shift+D"},
        {"Precompose", "Ctrl+Shift+C"},
    };
    auto lastU = std::make_shared<QElapsedTimer>();
    for (const auto& binding : bindings) {
        auto* action = menu.addAction(QString::fromUtf8(binding.title));
        action->setShortcut(QKeySequence(QString::fromUtf8(binding.sequence)));
        action->setShortcutVisibleInContextMenu(true);
        action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        action->setAutoRepeat(false);
        viewer->addAction(action);
        timeline->addAction(action);
        QObject::connect(action, &QAction::triggered, &window, [&window, action, lastU] {
            QString command = action->text();
            const bool keyframes = action->shortcut() == QKeySequence(Qt::Key_U);
            if (keyframes && lastU->isValid() && lastU->elapsed() <= 450) {
                command = "Modified Properties";
                lastU->invalidate();
            } else if (keyframes) {
                lastU->start();
            } else {
                lastU->invalidate();
            }
            window.statusBar()->showMessage(command + "  ·  Available in a later editing milestone", 3000);
        });
    }
    auto* modified = menu.addAction("Modified Properties (U U)");
    QObject::connect(modified, &QAction::triggered, &window, [&window] {
        window.statusBar()->showMessage("Modified Properties  ·  Available in a later editing milestone", 3000);
    });
}

} // namespace

std::unique_ptr<QMainWindow> makeWorkspace()
{
    auto window = std::make_unique<QMainWindow>();
    window->setFocusPolicy(Qt::StrongFocus);
    window->setFocus();
    window->setWindowTitle("LunarEditor — Penumbra");
    window->setStyleSheet(QString::fromLatin1(style));
    window->setDockOptions(QMainWindow::AllowNestedDocks | QMainWindow::AllowTabbedDocks);
    window->setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::North);
    window->setCorner(Qt::BottomLeftCorner, Qt::BottomDockWidgetArea);
    window->setCorner(Qt::BottomRightCorner, Qt::BottomDockWidgetArea);

    auto* project = dock(*window, "Project", projectPanel(), Qt::TopDockWidgetArea);
    project->setMinimumWidth(270);
    auto* controls = dock(*window, "Effect Controls", controlsPanel(), Qt::TopDockWidgetArea);
    auto* viewer = dock(*window, "Comp Viewer", makePreview(), Qt::TopDockWidgetArea);
    QLineEdit* search = nullptr;
    auto* effects = dock(*window, "Effects && Presets", effectsPanel(search), Qt::TopDockWidgetArea);
    effects->setObjectName("Effects & Presets");
    effects->setMinimumWidth(230);
    auto* timeline = dock(*window, "Timeline", makeTimeline(), Qt::BottomDockWidgetArea);

    window->splitDockWidget(project, viewer, Qt::Horizontal);
    window->splitDockWidget(viewer, effects, Qt::Horizontal);
    window->tabifyDockWidget(project, controls);
    project->raise();
    window->resizeDocks({project, viewer, effects}, {284, 1040, 264}, Qt::Horizontal);
    window->resizeDocks({viewer, timeline}, {615, 292}, Qt::Vertical);

    auto* menu = window->menuBar();
    menu->setNativeMenuBar(false);
    auto* file = menu->addMenu("&File");
    auto* quit = file->addAction("Quit LunarEditor");
    quit->setShortcut(QKeySequence::Quit);
    QObject::connect(quit, &QAction::triggered, window.get(), &QWidget::close);

    auto* shortcuts = menu->addMenu("&Shortcuts");
    addShortcuts(*window, *shortcuts, viewer->widget(), timeline->widget());

    auto* panels = menu->addMenu("&Window");
    for (auto* panel : {project, controls, viewer, effects, timeline})
        panels->addAction(panel->toggleViewAction());
    panels->addSeparator();
    auto* reset = panels->addAction("Reset Workspace");

    auto* toolbar = window->addToolBar("Workspace");
    toolbar->setObjectName("Workspace");
    toolbar->setMovable(false);
    toolbar->addWidget(label("LUNAR  /  EDITOR", "accent"));
    toolbar->addSeparator();
    auto* showViewer = toolbar->addAction("Composition");
    QObject::connect(showViewer, &QAction::triggered, viewer, [viewer] { viewer->show(); viewer->raise(); });
    auto* showEffects = toolbar->addAction("Find Effects");
    QObject::connect(showEffects, &QAction::triggered, effects, [effects, search] {
        effects->show();
        effects->raise();
        search->setFocus();
    });
    toolbar->addSeparator();
    toolbar->addAction(reset);
    const QByteArray defaultLayout = window->saveState();
    QObject::connect(reset, &QAction::triggered, window.get(), [main = window.get(), defaultLayout, project] {
        main->restoreState(defaultLayout);
        project->raise();
    });

    window->statusBar()->addWidget(label("Demo composition", "accent"));
    window->statusBar()->addPermanentWidget(label("P Position   ·   U Keyframes   ·   F9 Easy Ease   ·   Shortcuts menu", "muted"));
    return window;
}
