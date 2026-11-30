#include "workspace.hpp"
#include "session.hpp"
#include "../widgets/widgets.hpp"
#include "../widgets/timeline_widget.hpp"

#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QKeyEvent>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QDockWidget>
#include <QFile>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QVBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QStatusBar>
#include <QShowEvent>
#include <QToolBar>
#include <QTreeWidget>

#include <algorithm>
#include <memory>

namespace {

constexpr auto style = R"(
    QWidget { color: #e2e8ee; background: #1e1e22; font: 13px "Avenir Next"; }
    QMainWindow { background: #161618; }
    QMainWindow::separator { background: #161618; width: 5px; height: 5px; }
    QMainWindow::separator:hover { background: #2d8cff; }
    QMenuBar, QToolBar, QStatusBar { background: #19191c; }
    QMenuBar { padding: 3px 7px; }
    QMenuBar::item { padding: 5px 11px; background: transparent; }
    QMenu::item { padding: 6px 24px 6px 14px; }
    QMenuBar::item:selected, QMenu::item:selected { background: #284260; }
    QToolBar { spacing: 6px; border: 0; border-top: 1px solid #303640; padding: 6px 10px; }
    QToolBar::separator { width: 1px; background: #353b45; margin: 4px; }
    QToolButton { padding: 5px 10px; border: 1px solid transparent; border-radius: 3px; }
    QToolButton:hover { background: #2e3942; border-color: #435760; }
    QToolButton:pressed { background: #355258; }
    QToolButton:checked { background: #264568; border-color: #2d8cff; color: #e8f8f6; }
    QToolButton[channel="r"]:checked { background: #4d262b; border-color: #d96b6b; color: #ffdada; }
    QToolButton[channel="g"]:checked { background: #234532; border-color: #6bc785; color: #d8ffe4; }
    QToolButton[channel="b"]:checked { background: #223752; border-color: #6ba3e0; color: #dbeeff; }
    QToolButton[channel="a"]:checked { background: #3b424d; border-color: #c8d4e0; color: #f2f6fa; }
    QDockWidget::title { background: #242429; padding: 8px 10px; border-bottom: 1px solid #353b45; }
    QTabBar::tab { background: #1b1b1f; color: #aeb9c8; padding: 7px 12px; border-bottom: 2px solid #303640; }
    QTabBar::tab:selected { background: #282833; color: #e8f4f6; border-bottom-color: #2d8cff; }
    QTreeWidget { border: 0; background: #1e1e22; alternate-background-color: #242428; outline: none; }
    QTreeWidget::item { min-height: 29px; }
    QTreeWidget::item:selected { background: #263d5b; color: #e6f6f7; }
    QHeaderView::section { background: #222226; color: #aeb9c8; border: 0;
                           border-bottom: 1px solid #343b45; padding: 6px 8px; }
    QComboBox, QLineEdit { background: #161618; border: 1px solid #3a434f; border-radius: 4px;
                          padding: 4px 8px; min-height: 18px; }
    QComboBox { padding-right: 21px; }
    QComboBox QAbstractItemView { background: #242429; selection-background-color: #284260; }
    QComboBox:focus, QLineEdit:focus, QToolButton:focus, QCheckBox:focus {
        border: 1px solid #2d8cff;
    }
    QLabel[role="muted"] { color: #aeb9c8; }
    QLabel[role="accent"] { color: #2d8cff; font-weight: 600; }
    QStatusBar::item { border: 0; }
    QStatusBar QLabel { background: transparent; padding: 0 10px; }
)";

class WorkspaceWindow final : public QMainWindow {
public:
    QByteArray defaultLayout;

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

QLabel* label(const QString& text, const char* role)
{
    auto* result = new QLabel(text);
    result->setProperty("role", role);
    return result;
}

QWidget* projectPanel(StudioSession& session)
{
    auto* panel = new QWidget;
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 8);
    auto* tree = new QTreeWidget;
    tree->setAccessibleName("Project assets");
    tree->setHeaderLabels({"Name", "Type"});
    tree->header()->setStretchLastSection(false);
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tree->setAlternatingRowColors(true);
    layout->addWidget(tree, 1);
    auto* footer = label({}, "muted");
    layout->addWidget(footer);
    const auto refresh = [&session, tree, footer] {
        tree->clear();
        const auto& project = session.document().project();
        QTreeWidgetItem* precomps = nullptr;
        for (const auto& comp : project.comps) {
            if (comp.id != project.comps.front().id && !precomps)
                precomps = new QTreeWidgetItem(tree, {"Precomps", "Folder"});
            const QStringList columns{QString::fromStdString(comp.name), "Composition"};
            auto* item = comp.id == project.comps.front().id ? new QTreeWidgetItem(tree, columns)
                                                           : new QTreeWidgetItem(precomps, columns);
            item->setData(0, Qt::UserRole, QVariant::fromValue<qulonglong>(comp.id));
            if (comp.id == session.document().active_comp_id())
                tree->setCurrentItem(item);
        }
        if (!project.assets.empty()) {
            auto* artwork = new QTreeWidgetItem(tree, {"Artwork", "Folder"});
            for (const auto& asset : project.assets) {
                const QString type = asset.kind == lunar::AssetKind::Solid ? "Solid"
                    : asset.kind == lunar::AssetKind::Audio ? "Audio" : "Footage";
                new QTreeWidgetItem(artwork, {QString::fromStdString(asset.name), type});
            }
        }
        tree->expandAll();
        footer->setText(QString("  %1 compositions  /  %2")
                            .arg(project.comps.size())
                            .arg(project.assets.size() == 1 ? QString("1 artwork item")
                                                           : QString("%1 artwork items").arg(project.assets.size())));
    };
    QObject::connect(tree, &QTreeWidget::itemDoubleClicked, panel, [&session](QTreeWidgetItem* item) {
        session.openComposition(item->data(0, Qt::UserRole).toULongLong());
    });
    QObject::connect(&session, &StudioSession::sceneChanged, panel, refresh);
    refresh();
    return panel;
}

QWidget* controlsPanel(StudioSession& session)
{
    auto* panel = new QWidget;
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(13, 12, 13, 12);
    auto* heading = label({}, "accent");
    layout->addWidget(heading);
    auto* tree = new QTreeWidget;
    tree->setAccessibleName("Selected layer effect parameters");
    tree->setHeaderLabels({"Parameter", "Value"});
    tree->setColumnWidth(0, 150);
    layout->addWidget(tree);
    const auto refresh = [&session, heading, tree] {
        const auto comp = session.snapshot();
        const auto layer = std::ranges::find(comp->layers, session.selectedLayer(), &lunar::LayerState::id);
        tree->clear();
        heading->setText(layer == comp->layers.end() ? "No layer selected" : QString::fromStdString(layer->name));
        if (layer == comp->layers.end())
            return;
        for (const auto& effect : layer->effects) {
            auto* item = new QTreeWidgetItem(tree, {QString::fromStdString(effect.name),
                layer->effects_enabled && effect.enabled ? "On" : "Off"});
            for (const auto& param : effect.parameters) {
                QString value;
                if (const auto* number = std::get_if<double>(&param.base_value))
                    value = QString::number(*number);
                else if (const auto* vec = std::get_if<glm::dvec3>(&param.base_value))
                    value = QString("%1, %2, %3").arg(vec->x, 0, 'f', 2).arg(vec->y, 0, 'f', 2).arg(vec->z, 0, 'f', 2);
                auto name = QString::fromStdString(param.match_name);
                if (!name.isEmpty())
                    name[0] = name.front().toUpper();
                new QTreeWidgetItem(item, {name, value});
            }
            item->setExpanded(true);
        }
    };
    QObject::connect(&session, &StudioSession::sceneChanged, panel, refresh);
    QObject::connect(&session, &StudioSession::selectionChanged, panel, refresh);
    refresh();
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
    tree->setAccessibleName("Effects and presets");
    tree->setHeaderHidden(true);
    tree->setAlternatingRowColors(true);
    const auto category = [tree](const QString& title, const QStringList& descriptors) {
        auto* group = new QTreeWidgetItem(tree, {title});
        group->setForeground(0, QColor("#c2d2de"));
        for (const QString& id : descriptors) {
            QFile descriptor(":/effects/" + id + ".meta.json");
            if (!descriptor.open(QIODevice::ReadOnly))
                continue;
            const auto effect = QJsonDocument::fromJson(descriptor.readAll()).object();
            const auto name = effect.value("display_name").toString();
            if (!name.isEmpty())
                new QTreeWidgetItem(group, {name});
        }
        return group;
    };
    category("Blur & Sharpen", {"blur_mocurves", "unsharp_mask"})->setExpanded(true);
    category("Color Correction", {"brightness_contrast", "curves", "hue_sat", "change_color", "fill", "invert", "tritone"})->setExpanded(true);
    category("Distort", {"motion_tile", "ripple_dissolve", "turbulent_displace"});
    category("Layer Styles", {"bevel_alpha", "drop_shadow"});
    category("Stylize", {"deep_glow", "edge_rays", "stylize_folded", "stylize_led", "stylize_jpeg"})->setExpanded(true);
    category("Time", {"time_jitter"});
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

void addShortcuts(QMainWindow& window, QMenu& menu, StudioSession& session)
{
    using Reveal = StudioSession::Reveal;
    auto* guard = new ShortcutFocusGuard(window);
    const auto bind = [&](const QString& title, const QList<QKeySequence>& keys, auto handler) {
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
    };
    const auto reveal = [&](const QString& title, Qt::Key key, Reveal value) {
        bind(title, {QKeySequence(key)}, [&session, value] { session.toggleReveal(value); });
    };
    reveal("Position", Qt::Key_P, Reveal::Position);
    reveal("Scale", Qt::Key_S, Reveal::Scale);
    reveal("Rotation", Qt::Key_R, Reveal::Rotation);
    reveal("Opacity", Qt::Key_T, Reveal::Opacity);
    reveal("Anchor Point", Qt::Key_A, Reveal::Anchor);
    reveal("Masks", Qt::Key_M, Reveal::Masks);
    reveal("Effects", Qt::Key_E, Reveal::Effects);
    bind("Keyframes", {QKeySequence(Qt::Key_U)}, [&session, guard] {
        if (guard->lastU.isValid() && guard->lastU.elapsed() <= QApplication::doubleClickInterval()) {
            guard->lastU.invalidate();
            session.toggleReveal(Reveal::Modified);
        } else {
            guard->lastU.start();
            session.toggleReveal(Reveal::Animated);
        }
    });
    bind("Modified Properties (U U)", {}, [&session] { session.toggleReveal(Reveal::Modified); });
    bind("Easy Ease", {QKeySequence(Qt::Key_F9)}, [&session] { session.easyEase(); });
    bind("Play / Pause", {QKeySequence(Qt::Key_Space)}, [&session] { session.togglePlayback(); });
    bind("Set Work Area Start", {QKeySequence(Qt::Key_B)}, [&session] { session.setWorkArea(true); });
    bind("Set Work Area End", {QKeySequence(Qt::Key_N)}, [&session] { session.setWorkArea(false); });
    bind("Split Layer", {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_D)}, [&session] { session.splitLayer(); });
    bind("Precompose", {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C)}, [&session] { session.precompose(); });
    bind("Undo", QKeySequence::keyBindings(QKeySequence::Undo), [&session] { session.undo(); });
    bind("Redo", QKeySequence::keyBindings(QKeySequence::Redo), [&session] { session.redo(); });
}

} // namespace

std::unique_ptr<QMainWindow> makeWorkspace()
{
    auto window = std::make_unique<WorkspaceWindow>();
    window->setFocusPolicy(Qt::StrongFocus);
    window->setFocus();
    auto* session = new StudioSession(window.get());
    const auto refreshTitle = [main = window.get(), session] {
        main->setWindowTitle("LunarEditor — " + QString::fromStdString(session->snapshot()->name));
    };
    QObject::connect(session, &StudioSession::sceneChanged, window.get(), refreshTitle);
    refreshTitle();
    window->setStyleSheet(QString::fromLatin1(style));
    window->setDockOptions(QMainWindow::AllowNestedDocks | QMainWindow::AllowTabbedDocks);
    window->setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::North);
    window->setCorner(Qt::BottomLeftCorner, Qt::BottomDockWidgetArea);
    window->setCorner(Qt::BottomRightCorner, Qt::BottomDockWidgetArea);

    auto* project = dock(*window, "Project", projectPanel(*session), Qt::TopDockWidgetArea);
    project->setMinimumWidth(246);
    auto* controls = dock(*window, "Effect Controls", controlsPanel(*session), Qt::TopDockWidgetArea);
    auto* viewer = dock(*window, "Comp Viewer", makePreview(*session), Qt::TopDockWidgetArea);
    QLineEdit* search = nullptr;
    auto* effects = dock(*window, "Effects && Presets", effectsPanel(search), Qt::TopDockWidgetArea);
    effects->setObjectName("Effects & Presets");
    effects->setMinimumWidth(230);
    auto* timeline = dock(*window, "Timeline", makeTimelinePanel(*session), Qt::BottomDockWidgetArea);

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
    addShortcuts(*window, *shortcuts, *session);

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
    QObject::connect(reset, &QAction::triggered, window.get(), [main = window.get(), timeline, project] {
        if (!main->defaultLayout.isEmpty())
            main->restoreState(main->defaultLayout);
        if (auto* tracks = timeline->findChild<QWidget*>("timeline-tracks"))
            static_cast<TimelineWidget*>(tracks)->resetColumns();
        project->raise();
    });

    auto* playback = label("Composition", "accent");
    window->statusBar()->addWidget(playback);
    QObject::connect(session, &StudioSession::playbackChanged, playback, [session, playback] {
        playback->setText(session->playing() ? "Playing" : "Composition");
    });
    window->statusBar()->addPermanentWidget(label("P Position   ·   U Keyframes   ·   F9 Easy Ease   ·   Shortcuts menu", "muted"));
    return window;
}
