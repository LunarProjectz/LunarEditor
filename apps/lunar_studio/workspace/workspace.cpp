#include "workspace.hpp"
#include "effect_controls.hpp"
#include "project_panel.hpp"
#include "right_panels.hpp"
#include "session.hpp"
#include "../ui/icons.hpp"
#include "../ui/theme.hpp"
#include "../ui/tokens.hpp"
#include "../widgets/timeline_widget.hpp"
#include "../widgets/widgets.hpp"

#include <QAbstractSpinBox>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QComboBox>
#include <QCursor>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QSettings>
#include <QShowEvent>
#include <QStatusBar>
#include <QTextEdit>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>

namespace {

using namespace lunar;
using namespace lunar::ui;

class WorkspaceWindow final : public QMainWindow {
public:
    QByteArray defaultLayout;
    QByteArray preMaximizeLayout;
    QDockWidget* maximizedDock{nullptr};

    void toggleMaximizePanel(QDockWidget* target)
    {
        if (!target)
            return;
        if (maximizedDock) {
            if (!preMaximizeLayout.isEmpty())
                restoreState(preMaximizeLayout);
            maximizedDock = nullptr;
            preMaximizeLayout.clear();
            return;
        }
        preMaximizeLayout = saveState();
        maximizedDock = target;
        for (auto* d : findChildren<QDockWidget*>()) {
            if (d != target)
                d->hide();
        }
        target->show();
        target->raise();
    }

protected:
    void showEvent(QShowEvent* event) override
    {
        QMainWindow::showEvent(event);
        if (defaultLayout.isEmpty()) {
            layout()->activate();
            defaultLayout = saveState();
        }
    }
};

// Compact 22px AE-style dock title bar with panel menu & maximize button
QWidget* makeAeDockTitleBar(WorkspaceWindow& window, QDockWidget* dock, const QString& title)
{
    auto* bar = new QWidget(dock);
    bar->setObjectName("ae-dock-titlebar");
    bar->setFixedHeight(kTabHeight);
    bar->setStyleSheet(
        "QWidget#ae-dock-titlebar { background: #262626; border-bottom: 1px solid #1d1d1d; }"
        "QLabel { background: transparent; color: #dcdcdc; font-weight: 500; }"
        "QToolButton { background: transparent; border: 0; padding: 1px; }"
        "QToolButton:hover { background: #3a3a3a; }");
    auto* layout = new QHBoxLayout(bar);
    layout->setContentsMargins(8, 0, 4, 0);
    layout->setSpacing(4);

    auto* lbl = new QLabel(title, bar);
    layout->addWidget(lbl, 1);

    auto* menuBtn = new QToolButton(bar);
    menuBtn->setToolTip("Panel options");
    menuBtn->setIcon(makeIcon(IconId::Hamburger, 11, kTextMuted));
    menuBtn->setIconSize(QSize(11, 11));
    menuBtn->setFixedSize(16, 16);
    menuBtn->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(menuBtn);
    QObject::connect(menu->addAction("Maximize / Restore Panel\t`"), &QAction::triggered, &window,
                     [&window, dock] { window.toggleMaximizePanel(dock); });
    QObject::connect(menu->addAction("Float / Dock Panel"), &QAction::triggered, dock,
                     [dock] { dock->setFloating(!dock->isFloating()); });
    menu->addSeparator();
    QObject::connect(menu->addAction("Close Panel"), &QAction::triggered, dock, &QDockWidget::close);
    menuBtn->setMenu(menu);
    layout->addWidget(menuBtn);

    return bar;
}

QDockWidget* createDock(WorkspaceWindow& window, const QString& objectName, const QString& title,
                        QWidget* widget, Qt::DockWidgetArea area)
{
    auto* result = new QDockWidget(title, &window);
    result->setObjectName(objectName);
    result->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);
    result->setTitleBarWidget(makeAeDockTitleBar(window, result, title));
    result->setWidget(widget);
    window.addDockWidget(area, result);
    return result;
}

class ShortcutFocusGuard final : public QObject {
public:
    explicit ShortcutFocusGuard(QMainWindow& window) : QObject(&window), window_(window)
    {
        qApp->installEventFilter(this);
    }

    void track(QAction* action) { actions_.push_back(action); }
    QElapsedTimer lastU;

protected:
    bool eventFilter(QObject* target, QEvent* event) override
    {
        if (event->type() != QEvent::ShortcutOverride)
            return false;
        auto* widget = qobject_cast<QWidget*>(target);
        if (!widget || (widget != &window_ && !window_.isAncestorOf(widget)))
            return false;

        auto* key = static_cast<QKeyEvent*>(event);
        const QKeySequence sequence(key->keyCombination());
        if (sequence != QKeySequence(Qt::Key_U))
            lastU.invalidate();
        for (auto* parent = widget; parent && parent != &window_; parent = parent->parentWidget()) {
            if (qobject_cast<QLineEdit*>(parent) || qobject_cast<QTextEdit*>(parent)
                || qobject_cast<QPlainTextEdit*>(parent) || qobject_cast<QAbstractSpinBox*>(parent)
                || qobject_cast<QComboBox*>(parent)) {
                lastU.invalidate();
                if (std::ranges::any_of(actions_, [&sequence](QAction* action) {
                        return action->shortcuts().contains(sequence);
                    })) {
                    key->accept();
                    return true;
                }
            }
        }
        return false;
    }

private:
    QMainWindow& window_;
    QList<QAction*> actions_;
};

void addShortcuts(WorkspaceWindow& window, QMenu& shortcutsMenu, QMenu& editMenu, QMenu& layerMenu,
                  QMenu& animMenu, StudioSession& session, QDockWidget* timelineDock)
{
    using Reveal = StudioSession::Reveal;
    auto* guard = new ShortcutFocusGuard(window);

    const auto bind = [&](QMenu& menu, const QString& title, const QList<QKeySequence>& keys, auto handler) {
        auto* action = menu.addAction(title);
        action->setShortcuts(keys);
        action->setShortcutContext(Qt::WindowShortcut);
        action->setAutoRepeat(false);
        window.addAction(action);
        guard->track(action);
        QObject::connect(action, &QAction::triggered, &session, [handler, guard, keys] {
            if (!keys.contains(QKeySequence(Qt::Key_U)))
                guard->lastU.invalidate();
            handler();
        });
        return action;
    };

    // Edit menu core actions
    bind(editMenu, "Undo", QKeySequence::keyBindings(QKeySequence::Undo), [&session] { session.undo(); });
    bind(editMenu, "Redo", QKeySequence::keyBindings(QKeySequence::Redo), [&session] { session.redo(); });
    editMenu.addSeparator();
    bind(editMenu, "Duplicate Layer", {QKeySequence(Qt::CTRL | Qt::Key_D)}, [&session] { session.duplicateLayer(); });
    bind(editMenu, "Split Layer", {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_D)}, [&session] { session.splitLayer(); });
    bind(editMenu, "Pre-compose...", {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C)}, [&session] { session.precompose(); });
    editMenu.addSeparator();
    bind(editMenu, "Delete Selected Layers", {QKeySequence(Qt::Key_Delete), QKeySequence(Qt::Key_Backspace)},
         [&session] { session.deleteSelectedLayers(); });

    // Layer menu: New + Reveal properties
    auto* newMenu = layerMenu.addMenu("New");
    QObject::connect(newMenu->addAction("Solid..."), &QAction::triggered, &session, [&session] { session.addLayer(LayerKind::Solid); });
    QObject::connect(newMenu->addAction("Null Object"), &QAction::triggered, &session, [&session] { session.addLayer(LayerKind::Null); });
    QObject::connect(newMenu->addAction("Adjustment Layer"), &QAction::triggered, &session, [&session] { session.addLayer(LayerKind::Adjustment); });
    QObject::connect(newMenu->addAction("Shape Layer"), &QAction::triggered, &session, [&session] { session.addLayer(LayerKind::Shape); });
    QObject::connect(newMenu->addAction("Text"), &QAction::triggered, &session, [&session] { session.addLayer(LayerKind::Text); });
    layerMenu.addSeparator();

    const auto reveal = [&](const QString& title, Qt::Key key, Reveal value) {
        bind(shortcutsMenu, title, {QKeySequence(key)}, [&session, value] { session.toggleReveal(value); });
    };
    reveal("Position", Qt::Key_P, Reveal::Position);
    reveal("Scale", Qt::Key_S, Reveal::Scale);
    reveal("Rotation", Qt::Key_R, Reveal::Rotation);
    reveal("Opacity", Qt::Key_T, Reveal::Opacity);
    reveal("Anchor Point", Qt::Key_A, Reveal::Anchor);
    reveal("Masks", Qt::Key_M, Reveal::Masks);
    reveal("Effects", Qt::Key_E, Reveal::Effects);
    bind(shortcutsMenu, "Keyframes (U)", {QKeySequence(Qt::Key_U)}, [&session, guard] {
        if (guard->lastU.isValid() && guard->lastU.elapsed() <= QApplication::doubleClickInterval()) {
            guard->lastU.invalidate();
            session.toggleReveal(Reveal::Modified);
        } else {
            guard->lastU.start();
            session.toggleReveal(Reveal::Animated);
        }
    });
    bind(shortcutsMenu, "Modified Properties (U U)", {}, [&session] { session.toggleReveal(Reveal::Modified); });

    // Animation & Keyframe shortcuts
    bind(animMenu, "Easy Ease", {QKeySequence(Qt::Key_F9)}, [&session] { session.easyEase(); });
    bind(animMenu, "Easy Ease In", {QKeySequence(Qt::SHIFT | Qt::Key_F9)},
         [&session] { session.applyEaseToSelected(StudioSession::EaseKind::EasyEaseIn); });
    bind(animMenu, "Easy Ease Out", {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F9)},
         [&session] { session.applyEaseToSelected(StudioSession::EaseKind::EasyEaseOut); });
    animMenu.addSeparator();
    bind(animMenu, "Previous Keyframe", {QKeySequence(Qt::Key_J)}, [&session] { session.jumpToKeyframe(false); });
    bind(animMenu, "Next Keyframe", {QKeySequence(Qt::Key_K)}, [&session] { session.jumpToKeyframe(true); });
    animMenu.addSeparator();
    bind(animMenu, "Play / Pause", {QKeySequence(Qt::Key_Space)}, [&session] { session.togglePlayback(); });
    bind(animMenu, "Previous Frame", {QKeySequence(Qt::Key_PageUp)}, [&session] { session.stepFrames(-1); });
    bind(animMenu, "Next Frame", {QKeySequence(Qt::Key_PageDown)}, [&session] { session.stepFrames(1); });
    bind(animMenu, "Go to Start of Work Area", {QKeySequence(Qt::Key_Home)}, [&session] { session.jumpToWorkAreaEdge(false); });
    bind(animMenu, "Go to End of Work Area", {QKeySequence(Qt::Key_End)}, [&session] { session.jumpToWorkAreaEdge(true); });
    bind(animMenu, "Set Work Area Start", {QKeySequence(Qt::Key_B)}, [&session] { session.setWorkArea(true); });
    bind(animMenu, "Set Work Area End", {QKeySequence(Qt::Key_N)}, [&session] { session.setWorkArea(false); });
    bind(animMenu, "Toggle Graph Editor", {QKeySequence(Qt::SHIFT | Qt::Key_F3)}, [timelineDock] {
        if (auto* btn = timelineDock->findChild<QToolButton*>("timeline-graph-toggle"))
            btn->click();
    });

    // Main Tool Shortcuts (AE standard: V, H, Z, W, Y, C, Q, G)
    bind(shortcutsMenu, "Selection Tool", {QKeySequence(Qt::Key_V)}, [&session] { session.setActiveTool(StudioSession::Tool::Select); });
    bind(shortcutsMenu, "Hand Tool", {QKeySequence(Qt::Key_H)}, [&session] { session.setActiveTool(StudioSession::Tool::Hand); });
    bind(shortcutsMenu, "Zoom Tool", {QKeySequence(Qt::Key_Z)}, [&session] { session.setActiveTool(StudioSession::Tool::Zoom); });
    bind(shortcutsMenu, "Rotation Tool", {QKeySequence(Qt::Key_W)}, [&session] { session.setActiveTool(StudioSession::Tool::Rotate); });
    bind(shortcutsMenu, "Pan Behind (Anchor Point) Tool", {QKeySequence(Qt::Key_Y)}, [&session] { session.setActiveTool(StudioSession::Tool::Anchor); });
    bind(shortcutsMenu, "Camera Tool", {QKeySequence(Qt::Key_C)}, [&session] { session.setActiveTool(StudioSession::Tool::Camera); });
    bind(shortcutsMenu, "Shape Tool", {QKeySequence(Qt::Key_Q)}, [&session] { session.setActiveTool(StudioSession::Tool::Shape); });
    bind(shortcutsMenu, "Pen Tool", {QKeySequence(Qt::Key_G)}, [&session] { session.setActiveTool(StudioSession::Tool::Pen); });

    // Panel Maximize / Restore shortcut (` grave/tilde)
    bind(shortcutsMenu, "Maximize / Restore Active Panel", {QKeySequence(Qt::Key_QuoteLeft)}, [&window] {
        QWidget* target = QApplication::widgetAt(QCursor::pos());
        if (!target)
            target = QApplication::focusWidget();
        QDockWidget* dock = nullptr;
        for (QWidget* cur = target; cur; cur = cur->parentWidget()) {
            if (auto* d = qobject_cast<QDockWidget*>(cur)) {
                dock = d;
                break;
            }
        }
        if (!dock)
            dock = window.findChild<QDockWidget*>("Comp Viewer");
        window.toggleMaximizePanel(dock);
    });
}

} // namespace

std::unique_ptr<QMainWindow> makeWorkspace()
{
    auto window = std::make_unique<WorkspaceWindow>();
    window->setObjectName("lunar-main-window");
    window->setFocusPolicy(Qt::StrongFocus);
    window->setFocus();

    applyAfterEffectsTheme(*window);

    auto* session = new StudioSession(window.get());
    const auto refreshTitle = [main = window.get(), session] {
        if (const auto snap = session->snapshot())
            main->setWindowTitle("LunarEditor \u2014 " + QString::fromStdString(snap->name));
    };
    QObject::connect(session, &StudioSession::sceneChanged, window.get(), refreshTitle);
    refreshTitle();

    window->setDockOptions(QMainWindow::AllowNestedDocks | QMainWindow::AllowTabbedDocks | QMainWindow::AnimatedDocks);
    window->setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::North);
    window->setCorner(Qt::BottomLeftCorner, Qt::BottomDockWidgetArea);
    window->setCorner(Qt::BottomRightCorner, Qt::BottomDockWidgetArea);

    // Construct all After Effects workspace panels
    auto* project = createDock(*window, "Project", "Project", makeProjectPanel(*session), Qt::TopDockWidgetArea);
    project->setMinimumWidth(180);

    auto* controls = createDock(*window, "Effect Controls", "Effect Controls", makeEffectControls(*session), Qt::TopDockWidgetArea);
    controls->setMinimumWidth(180);

    auto* viewer = createDock(*window, "Comp Viewer", "Composition", makePreview(*session), Qt::TopDockWidgetArea);
    viewer->setMinimumWidth(280);

    auto* properties = createDock(*window, "Properties", "Properties", makePropertiesPanel(*session), Qt::TopDockWidgetArea);
    properties->setMinimumWidth(190);

    auto* info = createDock(*window, "Info", "Info", makeInfoPanel(*session), Qt::TopDockWidgetArea);

    auto* previewDock = createDock(*window, "Preview", "Preview", makePreviewPanel(*session), Qt::TopDockWidgetArea);
    auto* alignDock = createDock(*window, "Align", "Align", makeAlignPanel(*session), Qt::TopDockWidgetArea);

    QLineEdit* effectsSearch = nullptr;
    auto* effects = createDock(*window, "Effects & Presets", "Effects & Presets",
                               makeEffectsPresetsPanel(*session, effectsSearch), Qt::TopDockWidgetArea);
    effects->setMinimumWidth(190);

    auto* timeline = createDock(*window, "Timeline", "Timeline", makeTimelinePanel(*session), Qt::BottomDockWidgetArea);
    timeline->setMinimumHeight(180);

    // Arrange exact AE 3-column upper layout + full-width bottom Timeline:
    // First create all horizontal & vertical splits BEFORE tabifying secondary docks!
    // [ Project | Effect Controls ]  [ Comp Viewer ]  [ Properties | Info ]
    //                                                  [ Preview | Align   ]
    //                                                  [ Effects & Presets ]
    // [                      Timeline / Integrated Graph Editor              ]
    window->splitDockWidget(project, viewer, Qt::Horizontal);
    window->splitDockWidget(viewer, properties, Qt::Horizontal);
    window->splitDockWidget(properties, previewDock, Qt::Vertical);
    window->splitDockWidget(previewDock, effects, Qt::Vertical);

    // Tabify secondary docks AFTER splits exist so Qt preserves every vertical band
    window->tabifyDockWidget(project, controls);
    window->tabifyDockWidget(properties, info);
    window->tabifyDockWidget(previewDock, alignDock);

    // Collapse duplicate dock titlebars when a dock is tabified (tab bar already shows its title!)
    for (auto* tabbed : {project, controls, properties, info, previewDock, alignDock}) {
        auto* emptyTitle = new QWidget(tabbed);
        emptyTitle->setFixedHeight(0);
        tabbed->setTitleBarWidget(emptyTitle);
    }

    project->raise();
    properties->raise();
    previewDock->raise();

    window->resizeDocks({project, viewer, properties}, {268, 1024, 300}, Qt::Horizontal);
    window->resizeDocks({properties, previewDock, effects}, {230, 125, 245}, Qt::Vertical);
    window->resizeDocks({viewer, timeline}, {600, 322}, Qt::Vertical);

    // Menu Bar (After Effects layout)
    auto* menuBar = window->menuBar();
    menuBar->setNativeMenuBar(false);

    auto* fileMenu = menuBar->addMenu("&File");
    QObject::connect(fileMenu->addAction("New Composition\tCtrl+N"), &QAction::triggered, session,
                     &StudioSession::createNewComposition);
    fileMenu->addSeparator();
    auto* quitAct = fileMenu->addAction("Quit LunarEditor");
    quitAct->setShortcut(QKeySequence::Quit);
    QObject::connect(quitAct, &QAction::triggered, window.get(), &QWidget::close);

    auto* editMenu = menuBar->addMenu("&Edit");
    auto* compMenu = menuBar->addMenu("&Composition");
    QObject::connect(compMenu->addAction("New Composition..."), &QAction::triggered, session,
                     &StudioSession::createNewComposition);
    auto* layerMenu = menuBar->addMenu("&Layer");
    auto* animMenu = menuBar->addMenu("&Animation");
    auto* shortcutsMenu = menuBar->addMenu("&Shortcuts");
    addShortcuts(*window, *shortcutsMenu, *editMenu, *layerMenu, *animMenu, *session, timeline);

    auto* windowMenu = menuBar->addMenu("&Window");
    const std::initializer_list<QDockWidget*> allDocks{
        project, controls, viewer, properties, info, previewDock, alignDock, effects, timeline};
    for (auto* d : allDocks)
        windowMenu->addAction(d->toggleViewAction());
    windowMenu->addSeparator();

    const auto applyReset = [main = window.get(), timeline, project, properties, previewDock] {
        main->maximizedDock = nullptr;
        main->preMaximizeLayout.clear();
        if (!main->defaultLayout.isEmpty())
            main->restoreState(main->defaultLayout);
        if (auto* tracks = timeline->findChild<TimelineWidget*>("timeline-tracks")) {
            tracks->resetColumns();
            tracks->setGraphVisible(false);
        }
        project->raise();
        properties->raise();
        previewDock->raise();
    };

    auto* saveWsAct = windowMenu->addAction("Save Custom Workspace...");
    auto* loadWsAct = windowMenu->addAction("Load Custom Workspace...");
    auto* resetAct = windowMenu->addAction("Reset Workspace");
    QObject::connect(resetAct, &QAction::triggered, window.get(), applyReset);

    QObject::connect(saveWsAct, &QAction::triggered, window.get(), [main = window.get()] {
        bool ok = false;
        const QString name = QInputDialog::getText(main, "Save Workspace", "Workspace Name:",
                                                   QLineEdit::Normal, "My Workspace", &ok);
        if (ok && !name.trimmed().isEmpty()) {
            QSettings s;
            s.beginGroup("workspace/customLayouts");
            s.setValue(name.trimmed(), main->saveState());
            s.endGroup();
        }
    });
    QObject::connect(loadWsAct, &QAction::triggered, window.get(), [main = window.get()] {
        QSettings s;
        s.beginGroup("workspace/customLayouts");
        const QStringList names = s.childKeys();
        if (names.isEmpty())
            return;
        bool ok = false;
        const QString picked = QInputDialog::getItem(main, "Load Workspace", "Saved Workspaces:", names, 0, false, &ok);
        if (ok && !picked.isEmpty()) {
            const QByteArray state = s.value(picked).toByteArray();
            if (!state.isEmpty())
                main->restoreState(state);
        }
    });

    // Main AE Compact Icon Toolbar (28px height)
    auto* toolbar = window->addToolBar("Tools");
    toolbar->setObjectName("Workspace");
    toolbar->setMovable(false);
    toolbar->setFixedHeight(kToolbarHeight);
    toolbar->setIconSize(QSize(15, 15));

    // Subtle LunarEditor brand badge on far left
    auto* brand = new QLabel("  LUNAR  ", toolbar);
    brand->setObjectName("toolbar-brand");
    brand->setStyleSheet("color: #629ef2; font-weight: 700; font-size: 10px; letter-spacing: 1px; background: transparent;");
    toolbar->addWidget(brand);
    toolbar->addSeparator();

    auto* toolGroup = new QActionGroup(toolbar);
    toolGroup->setExclusive(true);

    struct ToolDef {
        StudioSession::Tool tool;
        IconId icon;
        const char* objName;
        const char* tip;
    };
    const std::array<ToolDef, 8> toolDefs{{
        {StudioSession::Tool::Select, IconId::Select, "tool-select", "Selection Tool (V)"},
        {StudioSession::Tool::Hand, IconId::Hand, "tool-hand", "Hand Tool (H)"},
        {StudioSession::Tool::Zoom, IconId::Zoom, "tool-zoom", "Zoom Tool (Z)"},
        {StudioSession::Tool::Rotate, IconId::Rotate, "tool-rotate", "Rotation Tool (W)"},
        {StudioSession::Tool::Camera, IconId::Camera, "tool-camera", "Unified Camera Tool (C)"},
        {StudioSession::Tool::Anchor, IconId::Anchor, "tool-anchor", "Pan Behind / Anchor Point Tool (Y)"},
        {StudioSession::Tool::Pen, IconId::Pen, "tool-pen", "Pen Tool (G)"},
        {StudioSession::Tool::Text, IconId::Text, "tool-text", "Horizontal Type Tool"},
    }};

    QHash<int, QToolButton*> toolButtons;
    const auto addToolBtn = [&](StudioSession::Tool t, IconId icon, const char* objName, const char* tip) {
        auto* btn = new QToolButton(toolbar);
        btn->setObjectName(objName);
        btn->setToolTip(tip);
        btn->setIcon(makeIcon(icon, 15));
        btn->setIconSize(QSize(15, 15));
        btn->setCheckable(true);
        btn->setFixedSize(24, 22);
        QObject::connect(btn, &QToolButton::clicked, session, [session, t] { session->setActiveTool(t); });
        toolbar->addWidget(btn);
        toolButtons.insert(static_cast<int>(t), btn);
        return btn;
    };

    for (int i = 0; i < 6; ++i)
        addToolBtn(toolDefs[static_cast<std::size_t>(i)].tool,
                   toolDefs[static_cast<std::size_t>(i)].icon,
                   toolDefs[static_cast<std::size_t>(i)].objName,
                   toolDefs[static_cast<std::size_t>(i)].tip);

    // Shape tool with flyout menu (Rectangle / Ellipse / Star)
    auto* shapeBtn = addToolBtn(StudioSession::Tool::Shape, IconId::ShapeRect, "tool-shape", "Shape Tool (Q) — Hold for Rectangle/Ellipse/Star");
    shapeBtn->setPopupMode(QToolButton::MenuButtonPopup);
    shapeBtn->setFixedWidth(30);
    auto* shapeMenu = new QMenu(shapeBtn);
    QObject::connect(shapeMenu->addAction(makeIcon(IconId::ShapeRect, 14), "Rectangle Tool (Q)"), &QAction::triggered, shapeBtn,
                     [session, shapeBtn] {
                         shapeBtn->setIcon(makeIcon(IconId::ShapeRect, 15));
                         session->setActiveTool(StudioSession::Tool::Shape);
                     });
    QObject::connect(shapeMenu->addAction(makeIcon(IconId::ShapeEllipse, 14), "Ellipse Tool (Q)"), &QAction::triggered, shapeBtn,
                     [session, shapeBtn] {
                         shapeBtn->setIcon(makeIcon(IconId::ShapeEllipse, 15));
                         session->setActiveTool(StudioSession::Tool::Shape);
                     });
    QObject::connect(shapeMenu->addAction(makeIcon(IconId::ShapeStar, 14), "Star Tool (Q)"), &QAction::triggered, shapeBtn,
                     [session, shapeBtn] {
                         shapeBtn->setIcon(makeIcon(IconId::ShapeStar, 15));
                         session->setActiveTool(StudioSession::Tool::Shape);
                     });
    shapeBtn->setMenu(shapeMenu);

    addToolBtn(toolDefs[6].tool, toolDefs[6].icon, toolDefs[6].objName, toolDefs[6].tip);
    addToolBtn(toolDefs[7].tool, toolDefs[7].icon, toolDefs[7].objName, toolDefs[7].tip);

    toolbar->addSeparator();

    // Snapping toggle button
    auto* snapBtn = new QToolButton(toolbar);
    snapBtn->setObjectName("tool-snapping");
    snapBtn->setToolTip("Toggle Frame & Guide Snapping");
    snapBtn->setIcon(makeIcon(IconId::Snap, 14));
    snapBtn->setIconSize(QSize(14, 14));
    snapBtn->setText("Snapping");
    snapBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    snapBtn->setCheckable(true);
    snapBtn->setChecked(session->snapping());
    snapBtn->setFixedHeight(22);
    QObject::connect(snapBtn, &QToolButton::toggled, session, &StudioSession::setSnapping);
    QObject::connect(session, &StudioSession::snappingChanged, snapBtn, [session, snapBtn] {
        snapBtn->setChecked(session->snapping());
    });
    toolbar->addWidget(snapBtn);

    const auto syncToolButtons = [session, toolButtons] {
        const int active = static_cast<int>(session->activeTool());
        for (auto it = toolButtons.cbegin(); it != toolButtons.cend(); ++it)
            it.value()->setChecked(it.key() == active);
    };
    QObject::connect(session, &StudioSession::toolChanged, toolbar, syncToolButtons);
    syncToolButtons();

    // Right-aligned AE Workspace Switcher Tabs (Default | Animation | Effects | Reset)
    auto* spacer = new QWidget(toolbar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    spacer->setStyleSheet("background: transparent;");
    toolbar->addWidget(spacer);

    const auto makeWsBtn = [toolbar](const QString& label, const QString& objName, bool active = false) {
        auto* btn = new QToolButton(toolbar);
        btn->setObjectName(objName);
        btn->setText(label);
        btn->setCheckable(true);
        btn->setChecked(active);
        btn->setFixedHeight(22);
        btn->setStyleSheet(
            "QToolButton { background: transparent; border: 0; border-bottom: 2px solid transparent; padding: 0 8px; color: #a8a8a8; }"
            "QToolButton:hover { color: #ebebeb; background: #303030; }"
            "QToolButton:checked { color: #ebebeb; border-bottom: 2px solid #629ef2; background: #2c2c2c; }");
        toolbar->addWidget(btn);
        return btn;
    };

    auto* wsDefault = makeWsBtn("Default", "ws-preset-default", true);
    auto* wsAnimation = makeWsBtn("Animation", "ws-preset-animation");
    auto* wsEffects = makeWsBtn("Effects", "ws-preset-effects");

    const auto setActiveWsBtn = [wsDefault, wsAnimation, wsEffects](QToolButton* active) {
        for (auto* b : {wsDefault, wsAnimation, wsEffects})
            b->setChecked(b == active);
    };

    QObject::connect(wsDefault, &QToolButton::clicked, window.get(), [applyReset, setActiveWsBtn, wsDefault] {
        applyReset();
        setActiveWsBtn(wsDefault);
    });
    QObject::connect(wsAnimation, &QToolButton::clicked, window.get(),
                     [main = window.get(), viewer, timeline, previewDock, setActiveWsBtn, wsAnimation] {
                         if (!main->defaultLayout.isEmpty())
                             main->restoreState(main->defaultLayout);
                         previewDock->raise();
                         main->resizeDocks({viewer, timeline}, {470, 446}, Qt::Vertical);
                         if (auto* tracks = timeline->findChild<TimelineWidget*>("timeline-tracks"))
                             tracks->setGraphVisible(true);
                         setActiveWsBtn(wsAnimation);
                     });
    QObject::connect(wsEffects, &QToolButton::clicked, window.get(),
                     [main = window.get(), controls, effects, effectsSearch, setActiveWsBtn, wsEffects] {
                         if (!main->defaultLayout.isEmpty())
                             main->restoreState(main->defaultLayout);
                         controls->show();
                         controls->raise();
                         effects->show();
                         effects->raise();
                         if (effectsSearch)
                             effectsSearch->setFocus();
                         setActiveWsBtn(wsEffects);
                     });

    toolbar->addSeparator();
    auto* resetBtn = new QToolButton(toolbar);
    resetBtn->setObjectName("ws-reset-btn");
    resetBtn->setText("Reset");
    resetBtn->setToolTip("Reset Workspace to Default Layout");
    resetBtn->setFixedHeight(20);
    QObject::connect(resetBtn, &QToolButton::clicked, resetAct, &QAction::trigger);
    toolbar->addWidget(resetBtn);

    // Compact AE Status Bar (18px)
    window->statusBar()->setFixedHeight(20);
    auto* statusPlay = new QLabel("Ready  \u00b7  Dawn WebGPU", window.get());
    statusPlay->setProperty("role", "muted");
    window->statusBar()->addWidget(statusPlay);
    QObject::connect(session, &StudioSession::playbackChanged, statusPlay, [session, statusPlay] {
        statusPlay->setText(session->playing() ? "Playing  \u00b7  GPU Real-Time" : "Ready  \u00b7  Dawn WebGPU");
        statusPlay->setProperty("role", session->playing() ? "accent" : "muted");
        statusPlay->style()->unpolish(statusPlay);
        statusPlay->style()->polish(statusPlay);
    });

    auto* statusHints = new QLabel("P Pos  \u00b7  S Scale  \u00b7  R Rot  \u00b7  T Opacity  \u00b7  U Keys  \u00b7  F9 Easy Ease  \u00b7  ` Maximize", window.get());
    statusHints->setProperty("role", "muted");
    window->statusBar()->addPermanentWidget(statusHints);

    return window;
}
