#include "widgets/viewport.hpp"
#include "workspace/session.hpp"
#include "workspace/workspace.hpp"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QGuiApplication>
#include <QSettings>
#include <QStyleFactory>
#include <QTimer>
#include <QToolButton>

#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <iostream>

namespace {

int runViewportBenchmark(QApplication& app, int durationMs)
{
    if (ViewportWidget::isOffscreenPlatform()) {
        qCritical("Native viewport benchmark requires a live native platform (macOS/Windows), not '%s'.",
                  qPrintable(QGuiApplication::platformName()));
        return 1;
    }

    auto window = makeWorkspace();
    window->resize(1600, 1000);
    window->show();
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
    const QCommandLineOption captureLayout("capture-layout", "Use a fixed 1600 × 1000 workspace for native capture.");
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
    parser.addOption(viewportBenchmark);
    parser.addOption(durationOption);
    parser.process(app);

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
        return runViewportBenchmark(app, std::max(2000, parsedMs));
    }

    auto window = makeWorkspace();
    window->resize(1600, 1000);
    if (parser.isSet(captureLayout))
        window->setFixedSize(1600, 1000);
    if (parser.isSet(graphEditor)) {
        if (auto* toggle = window->findChild<QToolButton*>("timeline-graph-toggle"))
            toggle->click();
    }
    if (!wantScreenshot) {
        const bool restoreLayout = !parser.isSet(defaultLayout) && !parser.isSet(graphEditor)
            && !parser.isSet(captureLayout);
        QSettings settings;
        const auto layout = restoreLayout ? settings.value("workspace/layout").toByteArray() : QByteArray{};
        window->show();
        if (!layout.isEmpty())
            QTimer::singleShot(0, window.get(), [main = window.get(), layout] { main->restoreState(layout); });
        const int result = app.exec();
        if (restoreLayout)
            settings.setValue("workspace/layout", window->saveState());
        return result;
    }
    window->show();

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
