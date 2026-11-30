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
#include <QFrame>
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
#include <QStyle>
#include <QTextEdit>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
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

// Seamless 22px AE 2026 dock header: Title + subtle hamburger menu icon right beside it
QWidget* makeAeDockTitleBar(WorkspaceWindow& window, QDockWidget* dock, const QString& title)
{
    auto* bar = new QWidget(dock);
    bar->setObjectName("ae-dock-titlebar");
    bar->setFixedHeight(kTabHeight);
    bar->setStyleSheet(
        "QWidget#ae-dock-titlebar { background: #323232; border-bottom: 1px solid #242424; }"
        "QLabel { background: transparent; color: #dcdcdc; font-weight: 500; font-size: 11px; }"
        "QToolButton { background: transparent; border: 0; padding: 1px; }"
        "QToolButton:hover { background: #3e3e3e; border-radius: 2px; }");
    auto* layout = new QHBoxLayout(bar);
    layout->setContentsMargins(10, 0, 6, 0);
    layout->setSpacing(6);

    auto* lbl = new QLabel(title, bar);
    lbl->setObjectName("ae-dock-title-label");
    layout->addWidget(lbl);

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
    layout->addStretch(1);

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

    window->setDockOptions(QMainWindow::AllowNestedDocks | QMainWindow::AllowTabbedDocks | QMainWindow::AnimatedDocks);
    window->setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::North);

    // Construct all 9 After Effects 2026 workspace panels in TopDockWidgetArea so nested splits
    // reproduce AE's exact full-height right-hand panel rail while keeping every dock area consistent.
    auto* project = createDock(*window, "Project", "Project", makeProjectPanel(*session), Qt::TopDockWidgetArea);
    project->setMinimumWidth(190);

    auto* controls = createDock(*window, "Effect Controls", "Effect Controls", makeEffectControls(*session), Qt::TopDockWidgetArea);
    controls->setMinimumWidth(190);

    auto* viewer = createDock(*window, "Comp Viewer", "Composition", makePreview(*session), Qt::TopDockWidgetArea);
    viewer->setMinimumWidth(320);

    auto* properties = createDock(*window, "Properties", "Properties", makePropertiesPanel(*session), Qt::TopDockWidgetArea);
    properties->setMinimumWidth(210);

    auto* previewDock = createDock(*window, "Preview", "Preview", makePreviewPanel(*session), Qt::TopDockWidgetArea);
    auto* alignDock = createDock(*window, "Align", "Align", makeAlignPanel(*session), Qt::TopDockWidgetArea);
    auto* info = createDock(*window, "Info", "Info", makeInfoPanel(*session), Qt::TopDockWidgetArea);

    QLineEdit* effectsSearch = nullptr;
    auto* effects = createDock(*window, "Effects & Presets", "Effects & Presets",
                               makeEffectsPresetsPanel(*session, effectsSearch), Qt::TopDockWidgetArea);
    effects->setMinimumWidth(210);

    auto* timeline = createDock(*window, "Timeline", "Timeline", makeTimelinePanel(*session), Qt::TopDockWidgetArea);
    timeline->setMinimumHeight(200);

    // Exact AE 2026 nested dock topology (matching ref2_full1 & ref7_full2):
    // +-------------------------+----------------------------------+--------------------+
    // | Project | Effect Ctrls  |      Composition  Penumbra       | Properties|Preview |
    // |                         |                                  +--------------------+
    // |                         |                                  | Align              |
    // +-------------------------+----------------------------------+--------------------+
    // |                                                            | Info               |
    // |               Timeline / Integrated Graph Editor           +--------------------+
    // |                                                            | Effects & Presets  |
    // +------------------------------------------------------------+--------------------+
    window->splitDockWidget(project, properties, Qt::Horizontal);
    window->splitDockWidget(project, timeline, Qt::Vertical);
    window->splitDockWidget(project, viewer, Qt::Horizontal);
    window->splitDockWidget(properties, alignDock, Qt::Vertical);
    window->splitDockWidget(alignDock, info, Qt::Vertical);
    window->splitDockWidget(info, effects, Qt::Vertical);

    // Tabify secondary docks AFTER all splits so Qt preserves every nested rail band
    window->tabifyDockWidget(project, controls);
    window->tabifyDockWidget(properties, previewDock);

    // Collapse outer dock titlebars on tabified docks (tab bar already shows title) and Timeline (has its own AE comp tabs)
    for (auto* collapsed : {project, controls, properties, previewDock, timeline}) {
        auto* emptyTitle = new QWidget(collapsed);
        emptyTitle->setFixedHeight(0);
        collapsed->setTitleBarWidget(emptyTitle);
    }

    project->raise();
    properties->raise();

    // AE 2026 proportional sizing (~16% Project | ~68% Comp Viewer | ~16% Full-Height Right Rail)
    window->resizeDocks({project, viewer, properties}, {252, 1082, 260}, Qt::Horizontal);
    window->resizeDocks({viewer, timeline}, {585, 360}, Qt::Vertical);
    window->resizeDocks({properties, alignDock, info, effects}, {285, 96, 106, 420}, Qt::Vertical);

    const std::array<QDockWidget*, 9> allDocks{
        project, controls, viewer, properties, info, previewDock, alignDock, effects, timeline};

    // Single active-panel AE blue focus outline (matches ref2_full1 / ref7_full2)
    const auto updateFocusedDock = [allDocks](QDockWidget* active) {
        for (auto* d : allDocks) {
            const bool isFocused = (d == active);
            if (d->property("focusedPanel").toBool() != isFocused) {
                d->setProperty("focusedPanel", isFocused);
                d->style()->unpolish(d);
                d->style()->polish(d);
            }
        }
    };
    updateFocusedDock(viewer);
    QObject::connect(qApp, &QApplication::focusChanged, window.get(),
                     [main = window.get(), updateFocusedDock](QWidget*, QWidget* now) {
                         if (!now || !main->isAncestorOf(now))
                             return;
                         for (QWidget* cur = now; cur && cur != main; cur = cur->parentWidget()) {
                             if (auto* d = qobject_cast<QDockWidget*>(cur)) {
                                 updateFocusedDock(d);
                                 return;
                             }
                         }
                     });

    // Dynamic window title + AE Composition viewer title ("Composition  <compName>")
    const auto refreshTitle = [main = window.get(), viewer, session] {
        if (const auto snap = session->snapshot()) {
            const QString name = QString::fromStdString(snap->name);
            main->setWindowTitle("LunarEditor \u2014 " + name);
            if (auto* lbl = viewer->titleBarWidget()
                    ? viewer->titleBarWidget()->findChild<QLabel*>("ae-dock-title-label")
                    : nullptr) {
                lbl->setText("Composition  " + name);
            }
        }
    };
    QObject::connect(session, &StudioSession::sceneChanged, window.get(), refreshTitle);
    refreshTitle();

    // Menu Bar (native macOS menu bar so AE toolbar sits flush at top of window!)
    auto* menuBar = window->menuBar();
#if defined(Q_OS_MACOS)
    menuBar->setNativeMenuBar(true);
#else
    menuBar->setNativeMenuBar(false);
#endif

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
    for (auto* d : allDocks)
        windowMenu->addAction(d->toggleViewAction());
    windowMenu->addSeparator();

    const auto applyReset = [main = window.get(), timeline, project, properties, viewer, updateFocusedDock] {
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
        updateFocusedDock(viewer);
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

    // Main AE 2026 Application Toolbar (32px strip + 2px #1d1d1d gutter, mathematically centered)
    auto* toolbar = window->addToolBar("Tools");
    toolbar->setObjectName("Workspace");
    toolbar->setMovable(false);
    toolbar->setContentsMargins(0, 0, 0, 0);
    toolbar->setFixedHeight(kToolbarHeight);
    if (auto* tbLayout = toolbar->layout()) {
        tbLayout->setContentsMargins(0, 0, 0, 0);
        tbLayout->setSpacing(0);
    }

    auto* strip = new QWidget(toolbar);
    strip->setObjectName("ae-toolbar-strip");
    strip->setFixedHeight(kToolbarHeight - 2);
    strip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    strip->setStyleSheet("QWidget#ae-toolbar-strip { background: transparent; }");
    auto* stripLayout = new QHBoxLayout(strip);
    stripLayout->setContentsMargins(8, 0, 8, 0);
    stripLayout->setSpacing(3);
    toolbar->addWidget(strip);

    const auto addStripSep = [strip, stripLayout] {
        auto* sep = new QFrame(strip);
        sep->setFrameShape(QFrame::VLine);
        sep->setFixedSize(1, 16);
        sep->setStyleSheet("background: #464646; border: 0;");
        stripLayout->addSpacing(3);
        stripLayout->addWidget(sep, 0, Qt::AlignVCenter);
        stripLayout->addSpacing(3);
    };

    // Quiet AE-style rounded Lr app badge on far left
    auto* brand = new QLabel("Lr", strip);
    brand->setObjectName("toolbar-brand");
    brand->setAlignment(Qt::AlignCenter);
    brand->setFixedSize(21, 21);
    brand->setStyleSheet(
        "QLabel#toolbar-brand { background: #1c2c42; color: #7cb2ff; border: 1px solid #2f4c73;"
        " border-radius: 4px; font-weight: 700; font-size: 10px; }");
    stripLayout->addWidget(brand, 0, Qt::AlignVCenter);
    addStripSep();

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
        auto* btn = new QToolButton(strip);
        btn->setObjectName(objName);
        btn->setProperty("aeTool", true);
        btn->setToolTip(tip);
        btn->setIcon(makeIcon(icon, 16, kTextPrimary, Qt::white));
        btn->setIconSize(QSize(16, 16));
        btn->setCheckable(true);
        btn->setFixedSize(26, 24);
        QObject::connect(btn, &QToolButton::clicked, session, [session, t] { session->setActiveTool(t); });
        stripLayout->addWidget(btn, 0, Qt::AlignVCenter);
        toolButtons.insert(static_cast<int>(t), btn);
        return btn;
    };

    for (int i = 0; i < 6; ++i) {
        addToolBtn(toolDefs[static_cast<std::size_t>(i)].tool,
                   toolDefs[static_cast<std::size_t>(i)].icon,
                   toolDefs[static_cast<std::size_t>(i)].objName,
                   toolDefs[static_cast<std::size_t>(i)].tip);
        if (i == 2 || i == 5)
            addStripSep();
    }

    // Shape tool with clean long-press flyout menu (no Fusion split box — corner micro-triangle drawn in icon)
    auto* shapeBtn = addToolBtn(StudioSession::Tool::Shape, IconId::ShapeRect, "tool-shape",
                                "Shape Tool (Q) \u2014 Hold for Rectangle/Ellipse/Star");
    shapeBtn->setPopupMode(QToolButton::DelayedPopup);
    auto* shapeMenu = new QMenu(shapeBtn);
    QObject::connect(shapeMenu->addAction(makeIcon(IconId::ShapeRect, 14), "Rectangle Tool (Q)"), &QAction::triggered, shapeBtn,
                     [session, shapeBtn] {
                         shapeBtn->setIcon(makeIcon(IconId::ShapeRect, 16, kTextPrimary, Qt::white));
                         session->setActiveTool(StudioSession::Tool::Shape);
                     });
    QObject::connect(shapeMenu->addAction(makeIcon(IconId::ShapeEllipse, 14), "Ellipse Tool (Q)"), &QAction::triggered, shapeBtn,
                     [session, shapeBtn] {
                         shapeBtn->setIcon(makeIcon(IconId::ShapeEllipse, 16, kTextPrimary, Qt::white));
                         session->setActiveTool(StudioSession::Tool::Shape);
                     });
    QObject::connect(shapeMenu->addAction(makeIcon(IconId::ShapeStar, 14), "Star Tool (Q)"), &QAction::triggered, shapeBtn,
                     [session, shapeBtn] {
                         shapeBtn->setIcon(makeIcon(IconId::ShapeStar, 16, kTextPrimary, Qt::white));
                         session->setActiveTool(StudioSession::Tool::Shape);
                     });
    shapeBtn->setMenu(shapeMenu);

    addToolBtn(toolDefs[6].tool, toolDefs[6].icon, toolDefs[6].objName, toolDefs[6].tip);
    addToolBtn(toolDefs[7].tool, toolDefs[7].icon, toolDefs[7].objName, toolDefs[7].tip);

    addStripSep();

    // Snapping toggle button (flat AE tool style)
    auto* snapBtn = new QToolButton(strip);
    snapBtn->setObjectName("tool-snapping");
    snapBtn->setProperty("aeFlat", true);
    snapBtn->setToolTip("Toggle Frame & Guide Snapping");
    snapBtn->setIcon(makeIcon(IconId::Snap, 13, kTextSecondary, kAccentBlue));
    snapBtn->setIconSize(QSize(13, 13));
    snapBtn->setText("Snapping");
    snapBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    snapBtn->setCheckable(true);
    snapBtn->setChecked(session->snapping());
    snapBtn->setFixedHeight(22);
    QObject::connect(snapBtn, &QToolButton::toggled, session, &StudioSession::setSnapping);
    QObject::connect(session, &StudioSession::snappingChanged, snapBtn, [session, snapBtn] {
        snapBtn->setChecked(session->snapping());
    });
    stripLayout->addWidget(snapBtn, 0, Qt::AlignVCenter);

    const auto syncToolButtons = [session, toolButtons] {
        const int active = static_cast<int>(session->activeTool());
        for (auto it = toolButtons.cbegin(); it != toolButtons.cend(); ++it)
            it.value()->setChecked(it.key() == active);
    };
    QObject::connect(session, &StudioSession::toolChanged, toolbar, syncToolButtons);
    syncToolButtons();

    // Right-aligned AE 2026 Workspace Switcher Tabs (Default | Animation | Effects)
    stripLayout->addStretch(1);

    const auto makeWsBtn = [strip, stripLayout](const QString& label, const QString& objName, bool active = false) {
        auto* btn = new QToolButton(strip);
        btn->setObjectName(objName);
        btn->setProperty("workspaceTab", true);
        btn->setText(label);
        btn->setCheckable(true);
        btn->setChecked(active);
        btn->setFixedHeight(kToolbarHeight - 2);
        stripLayout->addWidget(btn, 0, Qt::AlignVCenter);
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
                     [main = window.get(), viewer, timeline, previewDock, setActiveWsBtn, wsAnimation, updateFocusedDock] {
                         if (!main->defaultLayout.isEmpty())
                             main->restoreState(main->defaultLayout);
                         previewDock->raise();
                         main->resizeDocks({viewer, timeline}, {465, 480}, Qt::Vertical);
                         if (auto* tracks = timeline->findChild<TimelineWidget*>("timeline-tracks"))
                             tracks->setGraphVisible(true);
                         setActiveWsBtn(wsAnimation);
                         updateFocusedDock(timeline);
                     });
    QObject::connect(wsEffects, &QToolButton::clicked, window.get(),
                     [main = window.get(), controls, effects, effectsSearch, setActiveWsBtn, wsEffects, updateFocusedDock] {
                         if (!main->defaultLayout.isEmpty())
                             main->restoreState(main->defaultLayout);
                         controls->show();
                         controls->raise();
                         effects->show();
                         effects->raise();
                         if (effectsSearch)
                             effectsSearch->setFocus();
                         setActiveWsBtn(wsEffects);
                         updateFocusedDock(effects);
                     });

    addStripSep();
    auto* resetBtn = new QToolButton(strip);
    resetBtn->setObjectName("ws-reset-btn");
    resetBtn->setProperty("aeFlat", true);
    resetBtn->setText("Reset");
    resetBtn->setToolTip("Reset Workspace to Default Layout");
    resetBtn->setFixedHeight(22);
    QObject::connect(resetBtn, &QToolButton::clicked, resetAct, &QAction::trigger);
    stripLayout->addWidget(resetBtn, 0, Qt::AlignVCenter);

    return window;
}
