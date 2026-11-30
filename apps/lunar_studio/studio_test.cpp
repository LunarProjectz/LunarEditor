#include "workspace/session.hpp"
#include "workspace/workspace.hpp"

#include <QDockWidget>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QStyleFactory>
#include <QTest>
#include <QTreeWidget>

#include <cmath>

class StudioTest final : public QObject {
    Q_OBJECT

private slots:
    void documentAndCommands()
    {
        StudioSession session;
        const auto original = session.snapshot();
        const auto initialLayer = session.selectedLayer();
        const auto time = session.playhead();

        session.easyEase();
        auto eased = session.snapshot();
        QCOMPARE(eased->layers[1].opacity.keyframes.back().in_interp, lunar::InterpMode::Bezier);
        QCOMPARE(original->layers[1].opacity.keyframes.back().in_interp, lunar::InterpMode::Linear);
        session.undo();
        QCOMPARE(*session.snapshot(), *original);
        session.redo();
        QCOMPARE(*session.snapshot(), *eased);

        session.splitLayer();
        auto split = session.snapshot();
        QCOMPARE(split->layers.size(), original->layers.size() + 1);
        const auto& later = split->layers[1];
        const auto& earlier = split->layers[2];
        QCOMPARE(later.in_point, time);
        QCOMPARE(earlier.out_point, time);
        QCOMPARE(later.start_time, earlier.start_time);
        QCOMPARE(earlier.id, initialLayer);
        QVERIFY(later.opacity.id != earlier.opacity.id);
        QVERIFY(later.effects.front().parameters.front().id != earlier.effects.front().parameters.front().id);
        QCOMPARE(session.selectedLayer(), later.id);

        session.precompose();
        const auto precomposed = session.snapshot();
        const auto childId = precomposed->layers[1].source_id;
        QCOMPARE(precomposed->layers[1].kind, lunar::LayerKind::Precomp);
        QCOMPARE(precomposed->layers[1].id, later.id);
        QCOMPARE(session.document().project().comps.size(), std::size_t{3});
        session.openComposition(childId);
        QCOMPARE(session.snapshot()->id, childId);
        session.undo();
        QCOMPARE(*session.snapshot(), *split);
        QCOMPARE(session.document().project().comps.size(), std::size_t{2});
        session.redo();
        QCOMPARE(*session.snapshot(), *precomposed);
    }

    void focusGuards()
    {
        auto window = makeWorkspace();
        window->show();
        QVERIFY(QTest::qWaitForWindowActive(window.get()));
        auto* session = window->findChild<StudioSession*>();
        QVERIFY(session);
        auto* dock = new QDockWidget("Test editors", window.get());
        auto* panel = new QWidget;
        auto* layout = new QVBoxLayout(panel);
        auto* text = new QTextEdit;
        auto* plain = new QPlainTextEdit;
        auto* spin = new QSpinBox;
        for (auto* editor : {static_cast<QWidget*>(text), static_cast<QWidget*>(plain), static_cast<QWidget*>(spin)})
            layout->addWidget(editor);
        dock->setWidget(panel);
        window->addDockWidget(Qt::TopDockWidgetArea, dock);
        for (auto* editor : {static_cast<QWidget*>(text), static_cast<QWidget*>(plain), static_cast<QWidget*>(spin)}) {
            editor->setFocus();
            QTest::keyClicks(editor->focusWidget(), "p a");
            QCOMPARE(session->reveal(), StudioSession::Reveal::None);
            QVERIFY(!session->playing());
        }
        QCOMPARE(text->toPlainText(), QString("p a"));
        QCOMPARE(plain->toPlainText(), QString("p a"));
    }

    void workspace()
    {
        auto window = makeWorkspace();
        window->resize(1600, 1000);
        window->show();
        QVERIFY(QTest::qWaitForWindowActive(window.get()));
        auto* session = window->findChild<StudioSession*>();
        QVERIFY(session);
        QCOMPARE(window->findChildren<QDockWidget*>().size(), 5);
        auto* project = window->findChild<QDockWidget*>("Project");
        auto* controls = window->findChild<QDockWidget*>("Effect Controls");
        auto* timeline = window->findChild<QDockWidget*>("Timeline");
        QVERIFY(project && controls && timeline);
        auto* tracks = timeline->findChild<QWidget*>("timeline-tracks");
        QVERIFY(tracks);
        QVERIFY(window->tabifiedDockWidgets(project).contains(controls));

        QTest::keyClick(window.get(), Qt::Key_P);
        QCOMPARE(session->reveal(), StudioSession::Reveal::Position);
        QVERIFY(timeline->findChild<QLabel*>()->text().contains("Position"));
        auto* projectTree = project->findChild<QTreeWidget*>();
        QVERIFY(projectTree);
        projectTree->setFocus();
        QTest::keyClick(projectTree, Qt::Key_U);
        QCOMPARE(session->reveal(), StudioSession::Reveal::Animated);
        QTest::keyClick(projectTree, Qt::Key_U);
        QCOMPARE(session->reveal(), StudioSession::Reveal::Modified);

        controls->raise();
        auto* effectTree = controls->findChild<QTreeWidget*>();
        QVERIFY(effectTree);
        QCOMPARE(effectTree->topLevelItem(0)->text(0), QString("Deep Glow"));
        effectTree->setFocus();
        QTest::keyClick(effectTree, Qt::Key_B);
        QCOMPARE(session->snapshot()->work_area_start, session->playhead());
        QTest::keyClick(effectTree, Qt::Key_N);
        QVERIFY(session->snapshot()->work_area_end > session->playhead());
        QTest::keySequence(effectTree, QKeySequence::Undo);
        QCOMPARE(session->snapshot()->work_area_end, session->snapshot()->duration);

        const auto time = session->playhead();
        QTest::keyClick(effectTree, Qt::Key_Space);
        QVERIFY(session->playing());
        QTRY_VERIFY(session->playhead() != time);
        QTest::keyClick(effectTree, Qt::Key_Space);
        QVERIFY(!session->playing());

        auto* search = window->findChild<QLineEdit*>();
        QVERIFY(search);
        search->setFocus();
        QTest::keyClicks(search, "p a u e b n");
        QCOMPARE(search->text(), QString("p a u e b n"));
        QCOMPARE(session->reveal(), StudioSession::Reveal::Modified);
        QVERIFY(!session->playing());
        const auto before = session->snapshot();
        QTest::keyClick(search, Qt::Key_D, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(session->snapshot(), before);
        search->setText("Deep Glow");
        auto* effects = window->findChild<QDockWidget*>("Effects & Presets");
        QVERIFY(effects);
        auto* catalog = effects->findChild<QTreeWidget*>();
        QCOMPARE(catalog->findItems("Deep Glow", Qt::MatchExactly | Qt::MatchRecursive).size(), 1);
        QVERIFY(!catalog->findItems("Deep Glow", Qt::MatchExactly | Qt::MatchRecursive).front()->isHidden());

        auto* viewer = window->findChild<QDockWidget*>("Comp Viewer");
        QVERIFY(viewer);
        const auto illustration = viewer->grab().toImage();
        QTest::mouseClick(tracks, Qt::LeftButton, Qt::NoModifier, QPoint(175, 111));
        QVERIFY(!session->snapshot()->layers[1].enabled);
        QVERIFY(illustration != viewer->grab().toImage());
        QCOMPARE(effectTree->topLevelItem(0)->text(0), QString("Deep Glow"));
        QTest::mouseClick(tracks, Qt::LeftButton, Qt::NoModifier, QPoint(75, 86));
        QCOMPARE(effectTree->topLevelItemCount(), 0);
        QTest::keyClick(tracks, Qt::Key_D, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(session->snapshot()->layers.size(), std::size_t{6});
        QTest::keyClick(tracks, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(session->document().project().comps.size(), std::size_t{3});

        project->raise();
        const auto openProjectItem = [projectTree](QTreeWidgetItem* item) {
            const auto point = projectTree->visualItemRect(item).center();
            QTest::mouseClick(projectTree->viewport(), Qt::LeftButton, Qt::NoModifier, point);
            QTest::mouseDClick(projectTree->viewport(), Qt::LeftButton, Qt::NoModifier, point);
        };
        auto* rig = projectTree->findItems("Eclipse Rig", Qt::MatchExactly | Qt::MatchRecursive).front();
        openProjectItem(rig);
        QCOMPARE(window->windowTitle(), QString("LunarEditor — Eclipse Rig"));
        openProjectItem(projectTree->topLevelItem(0));
        QCOMPARE(window->windowTitle(), QString("LunarEditor — Penumbra"));

        window->addDockWidget(Qt::RightDockWidgetArea, effects);
        timeline->hide();
        const auto saved = window->saveState();
        auto restored = makeWorkspace();
        QVERIFY(restored->restoreState(saved));
        QCOMPARE(restored->dockWidgetArea(restored->findChild<QDockWidget*>("Effects & Presets")),
                 Qt::RightDockWidgetArea);
        QVERIFY(restored->findChild<QDockWidget*>("Timeline")->isHidden());
    }

    void screenshot()
    {
        const auto path = qEnvironmentVariable("LUNAR_STUDIO_SCREENSHOT");
        if (path.isEmpty())
            QSKIP("Screenshot is produced by the capture test");
        const QImage source(path, "PNG");
        QVERIFY2(!source.isNull(), qPrintable(path));
        QCOMPARE(source.size(), QSize(1600, 1000));
        const auto image = source.convertToFormat(QImage::Format_RGB32);
        // Sample the original content in the composition, timeline and project regions.
        for (const auto& region : {QRect(500, 210, 600, 270), QRect(35, 760, 1510, 165), QRect(18, 125, 225, 220)}) {
            double sum = 0;
            double squared = 0;
            int samples = 0;
            for (int y = region.top(); y <= region.bottom(); y += 2) {
                for (int x = region.left(); x <= region.right(); x += 2) {
                    const int luminance = qGray(image.pixel(x, y));
                    sum += luminance;
                    squared += luminance * luminance;
                    ++samples;
                }
            }
            const double variance = squared / samples - std::pow(sum / samples, 2);
            QVERIFY2(variance > 24.0, qPrintable(QString("Pixel variance %1 in region at %2,%3")
                                                    .arg(variance).arg(region.x()).arg(region.y())));
        }
    }
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setStyle(QStyleFactory::create("Fusion"));
    StudioTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "studio_test.moc"
