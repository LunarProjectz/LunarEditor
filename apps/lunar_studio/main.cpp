#include "workspace/workspace.hpp"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QStyleFactory>

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("LunarEditor");
    app.setStyle(QStyleFactory::create("Fusion"));

    QCommandLineParser parser;
    parser.setApplicationDescription("LunarEditor composition workspace");
    parser.addHelpOption();
    const QCommandLineOption screenshot("screenshot", "Save the workspace as a PNG and exit.", "path");
    const QCommandLineOption screenshotDir("screenshot-dir", "Save workspace.png in the given directory and exit.", "dir");
    parser.addOption(screenshot);
    parser.addOption(screenshotDir);
    parser.process(app);
    if (parser.isSet(screenshot) && parser.isSet(screenshotDir)) {
        qCritical("Use either --screenshot or --screenshot-dir.");
        return 2;
    }

    auto window = makeWorkspace();
    window->resize(1600, 1000);
    window->show();
    if (!parser.isSet(screenshot) && !parser.isSet(screenshotDir))
        return app.exec();

    const QString path = parser.isSet(screenshot)
        ? parser.value(screenshot) : QDir(parser.value(screenshotDir)).filePath("workspace.png");
    app.processEvents();
    const QImage capture = window->grab().toImage();
    if (!QDir().mkpath(QFileInfo(path).absolutePath())
        || !capture.scaled(window->size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation).save(path, "PNG")) {
        qCritical("Unable to save workspace screenshot to %s", qPrintable(path));
        return 1;
    }
    return 0;
}
