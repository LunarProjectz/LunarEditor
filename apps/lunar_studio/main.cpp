#include "widgets/graph_editor.hpp"
#include "widgets/timeline_widget.hpp"
#include "widgets/viewport.hpp"
#include "workspace/effect_controls.hpp"
#include "workspace/session.hpp"
#include "workspace/workspace.hpp"

#include <QAction>
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMenu>
#include <QScreen>
#include <QSettings>
#include <QStyleFactory>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QWindow>

#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <iostream>

namespace {

QScreen* resolveScreen(const QString& spec)
{
    const auto screens = QGuiApplication::screens();
    if (screens.isEmpty())
        return nullptr;
    if (spec.isEmpty() || spec.compare("primary", Qt::CaseInsensitive) == 0)
        return QGuiApplication::primaryScreen();
    if (spec.compare("secondary", Qt::CaseInsensitive) == 0) {
        QScreen* primary = QGuiApplication::primaryScreen();
        for (QScreen* s : screens) {
            if (s && s != primary)
                return s;
        }
        return primary;
    }
    bool ok = false;
    const int idx = spec.toInt(&ok);
    if (ok && idx >= 0 && idx < screens.size())
        return screens.at(idx);
    return QGuiApplication::primaryScreen();
}

void placeWindowOnScreen(QWidget& window, const QString& screenSpec, bool withoutActivating)
{
    if (withoutActivating)
        window.setAttribute(Qt::WA_ShowWithoutActivating, true);
    if (screenSpec.isEmpty())
        return;
    if (QScreen* screen = resolveScreen(screenSpec)) {
        const QRect avail = screen->availableGeometry();
        const int x = avail.x() + std::max(0, (avail.width() - window.width()) / 2);
        const int y = avail.y() + std::max(0, (avail.height() - window.height()) / 2);
        if (!ViewportWidget::isOffscreenPlatform()) {
            (void)window.winId();
            if (QWindow* wh = window.windowHandle())
                wh->setScreen(screen);
        }
        window.move(x, y);
    }
}

void setViewerOverlays(QMainWindow& window, bool safeOn, bool bboxOn)
{
    if (auto* guides = window.findChild<QToolButton*>("viewport-guides-btn")) {
        if (auto* menu = guides->menu()) {
            for (auto* act : menu->actions()) {
                if (act->text().contains("Safe"))
                    act->setChecked(safeOn);
                else if (act->text().contains("Bounding"))
                    act->setChecked(bboxOn);
            }
        }
    }
}

void setLayerExpandedState(TimelineWidget* tracks, int layerIndex, bool want)
{
    if (tracks && tracks->isLayerExpanded(layerIndex) != want)
        tracks->toggleLayerExpanded(layerIndex);
}

void setGraphVisibleState(QToolButton* graphBtn, TimelineWidget* tracks, bool want)
{
    if (graphBtn && tracks && tracks->isGraphVisible() != want)
        graphBtn->click();
}

void applyQaState(QMainWindow& window, const QString& mode)
{
    auto* session = window.findChild<StudioSession*>();
    auto* tracks = window.findChild<TimelineWidget*>("timeline-tracks");
    auto* graphBtn = window.findChild<QToolButton*>("timeline-graph-toggle");
    auto* graph = window.findChild<GraphEditorWidget*>("timeline-embedded-graph");
    if (!session || !tracks)
        return;

    if (mode == "default") {
        setGraphVisibleState(graphBtn, tracks, false);
        setLayerExpandedState(tracks, 1, false);
        setViewerOverlays(window, false, false);
        if (auto* proj = window.findChild<QDockWidget*>("Project")) {
            proj->show();
            proj->raise();
        }
        if (auto* props = window.findChild<QDockWidget*>("Properties")) {
            props->show();
            props->raise();
        }
        if (auto* prev = window.findChild<QDockWidget*>("Preview")) {
            prev->show();
            prev->raise();
        }
    } else if (mode == "timeline_expanded") {
        setGraphVisibleState(graphBtn, tracks, false);
        setViewerOverlays(window, false, false);
        setLayerExpandedState(tracks, 1, true);
    } else if (mode == "speed_graph") {
        setViewerOverlays(window, false, false);
        session->easyEase();
        setLayerExpandedState(tracks, 1, true);
        setGraphVisibleState(graphBtn, tracks, true);
        if (graph) {
            graph->setGraphMode(lunar::GraphMode::Speed);
            graph->setShowReferenceGraph(false);
        }
    } else if (mode == "value_graph") {
        setViewerOverlays(window, false, false);
        session->easyEase();
        setLayerExpandedState(tracks, 1, true);
        setGraphVisibleState(graphBtn, tracks, true);
        if (graph) {
            graph->setGraphMode(lunar::GraphMode::Value);
            graph->setShowReferenceGraph(true);
        }
    } else if (mode == "effect_controls") {
        setGraphVisibleState(graphBtn, tracks, false);
        setLayerExpandedState(tracks, 1, false);
        setViewerOverlays(window, false, false);
        bool hasHue = false;
        bool hasShadow = false;
        if (const auto snap = session->snapshot()) {
            const auto selectedId = session->selectedLayer();
            for (const auto& candidate : snap->layers) {
                if (candidate.id != selectedId)
                    continue;
                for (const auto& fx : candidate.effects) {
                    if (fx.match_name == "hue_sat")
                        hasHue = true;
                    else if (fx.match_name == "drop_shadow")
                        hasShadow = true;
                }
                break;
            }
        }
        if (!hasHue)
            applyStudioEffect(*session, "hue_sat");
        if (!hasShadow)
            applyStudioEffect(*session, "drop_shadow");
        if (auto* controls = window.findChild<QDockWidget*>("Effect Controls")) {
            controls->show();
            controls->raise();
        }
    } else if (mode == "viewer_overlays") {
        setGraphVisibleState(graphBtn, tracks, false);
        setLayerExpandedState(tracks, 1, false);
        if (auto* proj = window.findChild<QDockWidget*>("Project")) {
            proj->show();
            proj->raise();
        }
        setViewerOverlays(window, true, true);
    } else if (mode == "docked_resized") {
        setGraphVisibleState(graphBtn, tracks, false);
        setViewerOverlays(window, false, false);
        if (auto* wsAnim = window.findChild<QToolButton*>("ws-preset-animation"))
            wsAnim->click();
        if (auto* align = window.findChild<QDockWidget*>("Align")) {
            align->show();
            align->raise();
        }
        setLayerExpandedState(tracks, 1, true);
    }
    window.update();
}

int runViewportBenchmark(QApplication& app, int durationMs, const QString& screenSpec)
{
    if (ViewportWidget::isOffscreenPlatform()) {
        qCritical("Native viewport benchmark requires a live native platform (macOS/Windows), not '%s'.",
                  qPrintable(QGuiApplication::platformName()));
        return 1;
    }

    auto window = makeWorkspace();
    window->resize(1600, 1000);
    const bool quiet = !screenSpec.isEmpty();
    placeWindowOnScreen(*window, screenSpec, quiet);
    window->show();
    if (!quiet)
        window->raise();

    auto* session = window->findChild<StudioSession*>();
    auto* viewport = window->findChild<ViewportWidget*>();
    if (!session || !viewport) {
        qCritical("Workspace did not expose StudioSession or ViewportWidget.");
        return 1;
    }

    // Wait for native GPU surface + ViewportRenderer initialization on the worker thread.
    if (!viewport->isNativeReady() && !viewport->hasFatalError()) {
        QEventLoop initLoop;
        QObject::connect(viewport, &ViewportWidget::nativeReadyChanged, &initLoop, [&initLoop](bool ready) {
            if (ready) {
                initLoop.quit();
            }
        });
        QObject::connect(viewport, &ViewportWidget::errorChanged, &initLoop, [&initLoop](const QString&, bool fatal) {
            if (fatal) {
                initLoop.quit();
            }
        });
        QTimer::singleShot(5000, &initLoop, &QEventLoop::quit);
        initLoop.exec();
    }

    if (viewport->hasFatalError() || !viewport->isNativeReady()) {
        const QString reason = viewport->lastError().isEmpty()
            ? QStringLiteral("Timed out waiting for native GPU viewport initialization.")
            : viewport->lastError();
        qCritical("Native viewport benchmark failed to initialize: %s", qPrintable(reason));
        window->close();
        window.reset();
        return 1;
    }

    const auto comp = session->snapshot();
    if (!comp || comp->duration <= 0) {
        qCritical("Active composition is empty.");
        window->close();
        window.reset();
        return 1;
    }

    const std::int64_t totalFrames = std::max<std::int64_t>(
        2, lunar::frame_from_ticks(comp->duration, comp->frame_rate));
    std::int64_t frameIndex = lunar::frame_from_ticks(session->playhead(), comp->frame_rate);

    if (viewport->stats().presentedFrames == 0U) {
        QEventLoop warmup;
        QObject::connect(viewport, &ViewportWidget::telemetryChanged, &warmup,
                         [&warmup](bool presented, double, std::uint32_t, std::uint32_t) {
            if (presented)
                warmup.quit();
        });
        QTimer::singleShot(15000, &warmup, &QEventLoop::quit);
        warmup.exec();
    }
    if (viewport->stats().presentedFrames == 0U) {
        qCritical("Viewport warm-up produced no presented frames.");
        return 1;
    }
    viewport->resetStats();

    QElapsedTimer wall;
    QElapsedTimer lastKick;
    wall.start();
    lastKick.start();

    const auto advanceFrame = [session, comp, totalFrames, &frameIndex, &lastKick] {
        frameIndex = (frameIndex + 1) % totalFrames;
        session->seek(lunar::ticks_from_frame(frameIndex, comp->frame_rate));
        lastKick.restart();
    };

    QEventLoop benchLoop;
    QObject::connect(&app, &QGuiApplication::lastWindowClosed, &benchLoop, &QEventLoop::quit);
    QObject::connect(
        viewport, &ViewportWidget::telemetryChanged, &benchLoop,
        [&wall, durationMs, &benchLoop, &advanceFrame](bool, double, std::uint32_t, std::uint32_t) {
            if (wall.elapsed() >= durationMs) {
                benchLoop.quit();
                return;
            }
            advanceFrame();
        });
    QObject::connect(
        viewport, &ViewportWidget::errorChanged, &benchLoop,
        [&benchLoop](const QString&, bool fatal) {
            if (fatal) {
                benchLoop.quit();
            }
        });

    QTimer watchdog;
    watchdog.setInterval(16);
    QObject::connect(&watchdog, &QTimer::timeout, &benchLoop, [&wall, &lastKick, durationMs, &benchLoop, &advanceFrame] {
        if (wall.elapsed() >= durationMs) {
            benchLoop.quit();
            return;
        }
        if (lastKick.elapsed() >= 50) {
            advanceFrame();
        }
    });
    watchdog.start();
    QTimer::singleShot(durationMs + 5000, &benchLoop, &QEventLoop::quit);

    advanceFrame();
    benchLoop.exec();
    watchdog.stop();

    const double elapsedMs = static_cast<double>(wall.nsecsElapsed()) / 1.0e6;
    const ViewportStats stats = viewport->stats();
    const auto physical = stats.lastPhysicalExtent.width > 0U && stats.lastPhysicalExtent.height > 0U
        ? stats.lastPhysicalExtent
        : viewport->surfaceExtent();
    const QSize logical = viewport->size();
    const double dpr = viewport->devicePixelRatioF();
    const auto compExtent = viewport->compositionExtent();

    const double presentFps = elapsedMs > 0.0
        ? (static_cast<double>(stats.presentedFrames) * 1000.0) / elapsedMs
        : 0.0;
    const double avgFrameMs = stats.presentedFrames > 0U
        ? stats.totalFrameMs / static_cast<double>(stats.presentedFrames)
        : 0.0;

    const bool ok = !stats.fatalError
        && stats.presentedFrames > 0U
        && elapsedMs >= 2000.0
        && physical.width > 0U
        && physical.height > 0U;

    std::cout << std::fixed << std::setprecision(2)
              << "[lunar_studio] viewport-benchmark\n"
              << "status=" << (ok ? "ok" : "failed") << "\n"
              << "platform=" << QGuiApplication::platformName().toStdString() << "\n"
              << "elapsed_ms=" << elapsedMs << "\n"
              << "presented_frames=" << stats.presentedFrames << "\n"
              << "failed_frames=" << stats.failedFrames << "\n"
              << "present_fps=" << presentFps << "\n"
              << "frame_ms_avg=" << avgFrameMs << "\n"
              << "frame_ms_min=" << stats.minFrameMs << "\n"
              << "frame_ms_max=" << stats.maxFrameMs << "\n"
              << "viewport_physical=" << physical.width << "x" << physical.height << "\n"
              << "viewport_logical=" << logical.width() << "x" << logical.height() << "\n"
              << "device_pixel_ratio=" << dpr << "\n"
              << "composition=" << compExtent.width << "x" << compExtent.height << "\n";
    if (!stats.lastError.isEmpty()) {
        std::cout << "last_error=" << stats.lastError.toStdString() << "\n";
    }
    std::cout.flush();

    window->close();
    window.reset();
    return ok ? 0 : 1;
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setOrganizationName("LunarEditor");
    app.setApplicationName("LunarEditor");
    app.setStyle(QStyleFactory::create("Fusion"));

    QCommandLineParser parser;
    parser.setApplicationDescription("LunarEditor composition workspace");
    parser.addHelpOption();
    const QCommandLineOption screenshot("screenshot", "Save the workspace as a PNG and exit.", "path");
    const QCommandLineOption screenshotDir("screenshot-dir", "Save workspace.png in the given directory and exit.", "dir");
    const QCommandLineOption defaultLayout("default-layout", "Open with the default workspace layout.");
    const QCommandLineOption graphEditor("graph-editor", "Open the Graph Editor in the default workspace.");
    const QCommandLineOption captureLayout("capture-layout", "Use a fixed 1600 \u00d7 1000 workspace for native capture.");
    const QCommandLineOption qaState("qa-state", "Configure workspace into a named QA view state.", "mode");
    const QCommandLineOption qaCommandFile(
        "qa-command-file",
        "Poll a command file to switch QA states inside a single window without reopening.",
        "path");
    const QCommandLineOption screenOption(
        "screen",
        "Target monitor for the window (primary, secondary, or screen index).",
        "spec");
    const QCommandLineOption viewportBenchmark(
        {"viewport-smoke", "viewport-benchmark"},
        "Present changing frames on the native GPU viewport over >=2s, log metrics, and exit.");
    const QCommandLineOption durationOption(
        "duration-ms",
        "Minimum duration in milliseconds for --viewport-smoke/--viewport-benchmark (default: 2200, min: 2000).",
        "ms",
        "2200");
    parser.addOption(screenshot);
    parser.addOption(screenshotDir);
    parser.addOption(defaultLayout);
    parser.addOption(graphEditor);
    parser.addOption(captureLayout);
    parser.addOption(qaState);
    parser.addOption(qaCommandFile);
    parser.addOption(screenOption);
    parser.addOption(viewportBenchmark);
    parser.addOption(durationOption);
    parser.process(app);

    const QString screenSpec = parser.value(screenOption);
    const bool wantScreenshot = parser.isSet(screenshot) || parser.isSet(screenshotDir);
    const bool wantBenchmark = parser.isSet(viewportBenchmark);
    if (parser.isSet(screenshot) && parser.isSet(screenshotDir)) {
        qCritical("Use either --screenshot or --screenshot-dir.");
        return 2;
    }
    if (wantScreenshot && wantBenchmark) {
        qCritical("Cannot combine --screenshot/--screenshot-dir with --viewport-smoke/--viewport-benchmark.");
        return 2;
    }

    if (wantBenchmark) {
        bool parsedOk = false;
        const int parsedMs = parser.value(durationOption).toInt(&parsedOk);
        if (!parsedOk || parsedMs <= 0) {
            qCritical("Invalid --duration-ms value: %s", qPrintable(parser.value(durationOption)));
            return 2;
        }
        return runViewportBenchmark(app, std::max(2000, parsedMs), screenSpec);
    }

    auto window = makeWorkspace();
    window->resize(1600, 1000);
    if (parser.isSet(captureLayout))
        window->setFixedSize(1600, 1000);
    if (parser.isSet(graphEditor)) {
        if (auto* toggle = window->findChild<QToolButton*>("timeline-graph-toggle"))
            toggle->click();
    }
    const QString qaMode = parser.value(qaState);
    const QString qaCmdPath = parser.value(qaCommandFile);
    const bool quietShow = !screenSpec.isEmpty() || !qaCmdPath.isEmpty();
    placeWindowOnScreen(*window, screenSpec, quietShow);

    if (!wantScreenshot) {
        const bool restoreLayout = !parser.isSet(defaultLayout) && !parser.isSet(graphEditor)
            && !parser.isSet(captureLayout) && qaMode.isEmpty() && qaCmdPath.isEmpty();
        QSettings settings;
        const auto layout = restoreLayout ? settings.value("workspace/layout").toByteArray() : QByteArray{};
        window->show();
        if (!qaMode.isEmpty())
            QTimer::singleShot(120, window.get(), [main = window.get(), qaMode] { applyQaState(*main, qaMode); });
        else if (!layout.isEmpty())
            QTimer::singleShot(0, window.get(), [main = window.get(), layout] { main->restoreState(layout); });

        QTimer qaPollTimer;
        int lastSeq = 0;
        if (!qaCmdPath.isEmpty()) {
            const QString ackPath = qaCmdPath + ".ack";
            qaPollTimer.setInterval(40);
            QObject::connect(&qaPollTimer, &QTimer::timeout, window.get(),
                             [main = window.get(), &app, qaCmdPath, ackPath, &lastSeq] {
                QFile f(qaCmdPath);
                if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
                    return;
                const QString line = QTextStream(&f).readAll().trimmed();
                if (line.isEmpty())
                    return;
                const QStringList parts = line.split(' ', Qt::SkipEmptyParts);
                if (parts.size() < 2)
                    return;
                bool ok = false;
                const int seq = parts[0].toInt(&ok);
                if (!ok || seq <= lastSeq)
                    return;
                lastSeq = seq;
                const QString cmd = parts[1];
                if (cmd == "quit") {
                    QFile ack(ackPath);
                    if (ack.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
                        QTextStream(&ack) << seq << " quit\n";
                    app.quit();
                    return;
                }
                if (cmd == "state" && parts.size() >= 3)
                    applyQaState(*main, parts[2]);
                QTimer::singleShot(160, main, [ackPath, seq] {
                    QFile ack(ackPath);
                    if (ack.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
                        QTextStream(&ack) << seq << " ready\n";
                });
            });
            qaPollTimer.start();
        }

        const int result = app.exec();
        if (restoreLayout)
            settings.setValue("workspace/layout", window->saveState());
        return result;
    }
    window->show();
    if (!qaMode.isEmpty())
        applyQaState(*window, qaMode);

    const QString path = parser.isSet(screenshot)
        ? parser.value(screenshot) : QDir(parser.value(screenshotDir)).filePath("workspace.png");
    app.processEvents();
    const QImage capture = window->grab().toImage();
    if (!QDir().mkpath(QFileInfo(path).absolutePath())
        || !capture.save(path, "PNG")) {
        qCritical("Unable to save workspace screenshot to %s", qPrintable(path));
        return 1;
    }
    return 0;
}
