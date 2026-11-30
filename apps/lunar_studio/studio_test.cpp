#include "lunar/gpu/render_graph.hpp"
#include "widgets/viewport.hpp"
#include "widgets/timeline_widget.hpp"
#include "workspace/session.hpp"
#include "workspace/workspace.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QScrollBar>
#include <QSettings>
#include <QTemporaryDir>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QStyleFactory>
#include <QTest>
#include <QTextEdit>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <cmath>
#include <initializer_list>
#include <string>

class StudioTest final : public QObject {
    Q_OBJECT

private slots:
    void documentAndCommands()
    {
        StudioSession session;
        const auto original = session.snapshot();
        const auto originalProject = session.projectSnapshot();
        QVERIFY(originalProject != nullptr);
        const auto initialLayer = session.selectedLayer();
        const auto time = session.playhead();

        session.easyEase();
        auto eased = session.snapshot();
        QVERIFY(session.projectSnapshot() != originalProject);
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

    void penumbraRenderGraph()
    {
        StudioSession session;
        const auto project = session.projectSnapshot();
        QVERIFY(project != nullptr);
        QCOMPARE(project->comps.size(), std::size_t{2});

        const auto verifyComp = [&project](const lunar::CompState& comp, std::initializer_list<std::int64_t> frames) {
            lunar::gpu::RenderConfig config;
            config.width = static_cast<std::uint32_t>(comp.width);
            config.height = static_cast<std::uint32_t>(comp.height);
            config.precision = lunar::gpu::Precision::Half;
            config.include_display_transform = true;

            lunar::gpu::RenderContext context;
            context.project = project.get();

            for (const std::int64_t frame : frames) {
                const auto ticks = lunar::ticks_from_frame(frame, comp.frame_rate);
                const auto graph = lunar::gpu::compile_render_graph(comp, ticks, config, context);
                QVERIFY(graph.root != lunar::gpu::kInvalidNode);
                QVERIFY2(graph.issues.empty(),
                         graph.issues.empty() ? "" : graph.issues.front().message.c_str());
                for (const auto& node : graph.nodes) {
                    QCOMPARE(node.status, lunar::gpu::RenderNodeStatus::Ready);
                    const bool supported = node.kind == lunar::gpu::RenderNodeKind::SolidColor
                        || node.kind == lunar::gpu::RenderNodeKind::MaskRaster
                        || node.kind == lunar::gpu::RenderNodeKind::PixelOp
                        || node.kind == lunar::gpu::RenderNodeKind::ComputeFX
                        || node.kind == lunar::gpu::RenderNodeKind::CompositeBlend
                        || node.kind == lunar::gpu::RenderNodeKind::OCIODisplay;
                    QVERIFY2(supported, std::string(lunar::gpu::render_node_kind_name(node.kind)).c_str());
                }
            }
        };

        verifyComp(project->comps[0], {0, 24, 68, 120, 191});
        verifyComp(project->comps[1], {0, 68});
    }

    void viewportControls()
    {
        auto window = makeWorkspace();
        window->resize(1600, 1000);
        window->show();
        QVERIFY(QTest::qWaitForWindowActive(window.get()));

        auto* viewer = window->findChild<QDockWidget*>("Comp Viewer");
        QVERIFY(viewer);
        auto* viewport = viewer->findChild<ViewportWidget*>("viewport-surface");
        QVERIFY(viewport);
        QVERIFY(!viewport->isNativeMode());

        auto* zoomCombo = viewer->findChild<QComboBox*>("viewport-zoom-combo");
        auto* zoomOut = viewer->findChild<QToolButton*>("viewport-zoom-out");
        auto* zoomIn = viewer->findChild<QToolButton*>("viewport-zoom-in");
        auto* resetView = viewer->findChild<QToolButton*>("viewport-reset-view");
        auto* panToggle = viewer->findChild<QToolButton*>("viewport-pan-toggle");
        auto* zoomReadout = viewer->findChild<QLabel*>("viewport-zoom-readout");
        auto* resCombo = viewer->findChild<QComboBox*>("viewport-resolution-combo");
        auto* channelR = viewer->findChild<QToolButton*>("channel-r");
        auto* channelG = viewer->findChild<QToolButton*>("channel-g");
        auto* channelB = viewer->findChild<QToolButton*>("channel-b");
        auto* channelA = viewer->findChild<QToolButton*>("channel-a");
        auto* checkerboard = viewer->findChild<QCheckBox*>("viewport-checkerboard");
        auto* frameHud = viewer->findChild<QLabel*>("viewport-frame-ms");
        auto* metrics = viewer->findChild<QLabel*>("viewport-metrics");
        QVERIFY(zoomCombo && zoomOut && zoomIn && resetView && panToggle && zoomReadout);
        QVERIFY(resCombo && channelR && channelG && channelB && channelA && checkerboard);
        QVERIFY(frameHud && metrics);

        QCOMPARE(viewport->view().channels, 0xFU);
        QVERIFY(viewport->view().checkerboard);
        QCOMPARE(viewport->view().zoom, 0.0);
        QVERIFY(viewport->effectiveZoom() > 0.0);
        QVERIFY(zoomReadout->text().contains("Fit"));
        QCOMPARE(frameHud->text(), QString("Offscreen"));
        QVERIFY(metrics->text().contains("1920"));

        // Explicit zoom + zoom in/out + pan + reset.
        zoomCombo->setCurrentIndex(3); // 100%
        QCOMPARE(viewport->view().zoom, 1.0);
        QCOMPARE(viewport->effectiveZoom(), 1.0);
        QCOMPARE(zoomReadout->text(), QString("100%"));

        zoomIn->click();
        QVERIFY(viewport->view().zoom > 1.1);
        zoomOut->click();
        QVERIFY(std::abs(viewport->view().zoom - 1.0) < 0.02);

        panToggle->click();
        QVERIFY(viewport->panToolActive());
        viewport->setPan(48.0, -32.0);
        QCOMPARE(viewport->view().pan_x, 48.0);
        QCOMPARE(viewport->view().pan_y, -32.0);

        resetView->click();
        QCOMPARE(viewport->view().zoom, 0.0);
        QCOMPARE(viewport->view().pan_x, 0.0);
        QCOMPARE(viewport->view().pan_y, 0.0);

        // Independent RGBA toggles.
        const QImage rgbImage = viewport->grab().toImage();
        channelA->click();
        QCOMPARE(viewport->view().channels, ViewportWidget::kChannelsRgb);
        channelA->click();
        QCOMPARE(viewport->view().channels, 0xFU);
        channelR->click();
        QCOMPARE(viewport->view().channels, 0xEU);
        channelG->click();
        channelB->click();
        QCOMPARE(viewport->view().channels, ViewportWidget::kChannelAlpha);
        const QImage alphaImage = viewport->grab().toImage();
        QVERIFY(alphaImage != rgbImage);

        // Restore RGBA and test checkerboard + resolution divisor.
        channelR->click();
        channelG->click();
        channelB->click();
        QCOMPARE(viewport->view().channels, 0xFU);

        checkerboard->click();
        QVERIFY(!viewport->view().checkerboard);
        resCombo->setCurrentIndex(1);
        QCOMPARE(viewport->resolutionDivisor(), std::uint32_t{2});
        resCombo->setCurrentIndex(2);
        QCOMPARE(viewport->resolutionDivisor(), std::uint32_t{4});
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
        auto* properties = timeline->findChild<QLabel*>("timeline-revealed-properties");
        QVERIFY(properties && properties->text().contains("Position"));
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
        QTest::mouseClick(tracks, Qt::LeftButton, Qt::NoModifier, QPoint(168, 93));
        QVERIFY(!session->snapshot()->layers[1].enabled);
        QVERIFY(illustration != viewer->grab().toImage());
        QCOMPARE(effectTree->topLevelItem(0)->text(0), QString("Deep Glow"));
        QTest::mouseClick(tracks, Qt::LeftButton, Qt::NoModifier, QPoint(75, 71));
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
        restored->resize(1600, 1000);
        restored->show();
        QVERIFY(restored->restoreState(saved));
        QCOMPARE(restored->dockWidgetArea(restored->findChild<QDockWidget*>("Effects & Presets")),
                 Qt::RightDockWidgetArea);
        QVERIFY(restored->findChild<QDockWidget*>("Timeline")->isHidden());
        const auto actions = restored->findChildren<QAction*>();
        const auto reset = std::ranges::find_if(actions, [](QAction* action) { return action->text() == "Reset Workspace"; });
        QVERIFY(reset != actions.end());
        (*reset)->trigger();
        QCOMPARE(restored->dockWidgetArea(restored->findChild<QDockWidget*>("Effects & Presets")),
                 Qt::TopDockWidgetArea);
        QVERIFY(restored->findChild<QDockWidget*>("Timeline")->isVisible());
    }

    void timelineEdits()
    {
        QSettings().remove("workspace/timelineColumns");
        StudioSession session;
        TimelineWidget timeline(session);
        timeline.resize(1200, 230);
        timeline.show();
        const auto original = session.snapshot();
        auto* scroll = timeline.findChild<QScrollBar*>("timeline-row-scroll");
        QVERIFY(scroll);
        constexpr int start = 666;
        const int end = timeline.width() - scroll->width() - 16;
        const int middle = (start + end) / 2;
        const auto y = 87;

        QTest::mousePress(&timeline, Qt::LeftButton, Qt::NoModifier, QPoint(end, y));
        QTest::mouseMove(&timeline, QPoint(middle, y));
        QCOMPARE(session.snapshot(), original);
        QTest::mouseRelease(&timeline, Qt::LeftButton, Qt::NoModifier, QPoint(middle, y));
        const auto expected = lunar::ticks_from_frame(
            lunar::frame_from_ticks(original->duration / 2, original->frame_rate), original->frame_rate);
        QCOMPARE(session.snapshot()->layers[1].out_point, expected);
        session.undo();
        QCOMPARE(session.snapshot()->layers[1].out_point, original->layers[1].out_point);

        QTest::mousePress(&timeline, Qt::LeftButton, Qt::NoModifier, QPoint(start, 49));
        QTest::mouseMove(&timeline, QPoint(middle, 49));
        QTest::mouseRelease(&timeline, Qt::LeftButton, Qt::NoModifier, QPoint(middle, 49));
        QCOMPARE(session.playhead(), expected);

        const auto key = original->layers[1].opacity.keyframes.front().time;
        const int diamond = start + static_cast<int>((key * (end - start) + original->duration / 2) / original->duration);
        QTest::mouseClick(&timeline, Qt::LeftButton, Qt::NoModifier, QPoint(diamond, 93));
        QCOMPARE(session.playhead(), key);

        QTest::mousePress(&timeline, Qt::LeftButton, Qt::NoModifier, QPoint(646, 93));
        QTest::mouseMove(&timeline, QPoint(75, 71));
        QTest::mouseRelease(&timeline, Qt::LeftButton, Qt::NoModifier, QPoint(75, 71));
        QCOMPARE(session.snapshot()->layers[1].parent_id, original->layers[0].id);
        session.undo();
        QCOMPARE(session.snapshot()->layers[1].parent_id, original->layers[1].parent_id);

        const auto choose = [&](int column, const QString& option, bool matte = false) {
            QTest::mouseClick(&timeline, Qt::LeftButton, Qt::NoModifier, QPoint(column, 93));
            auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if (!menu)
                return false;
            if (matte) {
                const auto actions = menu->actions();
                const auto target = std::ranges::find_if(actions, [](QAction* action) { return action->menu(); });
                if (target == actions.end())
                    return false;
                const auto modes = (*target)->menu()->actions();
                const auto mode = std::ranges::find_if(modes, [&](QAction* action) { return action->text() == option; });
                if (mode == modes.end())
                    return false;
                (*mode)->trigger();
            } else {
                const auto actions = menu->actions();
                const auto action = std::ranges::find_if(actions, [&](QAction* item) { return item->text() == option; });
                if (action == actions.end())
                    return false;
                (*action)->trigger();
            }
            menu->close();
            return true;
        };
        QVERIFY(choose(450, "Multiply"));
        QCOMPARE(session.snapshot()->layers[1].blend, lunar::BlendMode::Multiply);
        session.undo();
        QCOMPARE(session.snapshot()->layers[1].blend, original->layers[1].blend);

        QVERIFY(choose(526, "Luma Inverted", true));
        QCOMPARE(session.snapshot()->layers[1].track_matte_layer_id, original->layers[0].id);
        QCOMPARE(session.snapshot()->layers[1].mode, lunar::TrackMatteMode::LumaInverted);
        session.undo();
        QCOMPARE(session.snapshot()->layers[1].track_matte_layer_id, original->layers[1].track_matte_layer_id);

        QTest::mousePress(&timeline, Qt::LeftButton, Qt::NoModifier, QPoint(154, 47));
        QTest::mouseMove(&timeline, QPoint(174, 47));
        QTest::mouseRelease(&timeline, Qt::LeftButton, Qt::NoModifier, QPoint(174, 47));
        QCOMPARE(QSettings().value("workspace/timelineColumns").toList().front().toInt(), 174);
        TimelineWidget restored(session);
        restored.resize(1200, 230);
        restored.show();
        QTest::mouseMove(&restored, QPoint(174, 47));
        QCOMPARE(restored.cursor().shape(), Qt::SplitHCursor);
        restored.resetColumns();
        QVERIFY(!QSettings().contains("workspace/timelineColumns"));
    }

    void timelineQuality()
    {
        QSettings().remove("workspace/timelineColumns");
        StudioSession session;
        TimelineWidget timeline(session);
        timeline.resize(1200, 230);
        timeline.show();
        const auto original = session.snapshot();
        QCOMPARE(original->layers[1].quality, lunar::LayerQuality::Best);

        const QPoint qualityCell(250, 93);
        QTest::mouseClick(&timeline, Qt::LeftButton, Qt::NoModifier, qualityCell);
        QCOMPARE(session.snapshot()->layers[1].quality, lunar::LayerQuality::Draft);
        QCOMPARE(session.snapshot()->layers[0].quality, original->layers[0].quality);
        session.undo();
        QCOMPARE(session.snapshot()->layers[1].quality, lunar::LayerQuality::Best);
        session.redo();
        QCOMPARE(session.snapshot()->layers[1].quality, lunar::LayerQuality::Draft);
        QTest::mouseClick(&timeline, Qt::LeftButton, Qt::NoModifier, qualityCell);
        QCOMPARE(session.snapshot()->layers[1].quality, lunar::LayerQuality::Best);
    }

    void timelineVisiblePaint()
    {
        class AddLayers final : public lunar::ICommand {
        public:
            void apply(lunar::ProjectState& project) override
            {
                auto& comp = project.comps.front();
                originalCount = comp.layers.size();
                for (int i = 0; i < 2000; ++i) {
                    lunar::LayerState layer;
                    layer.name = "Benchmark Layer " + std::to_string(i);
                    layer.out_point = comp.duration;
                    comp.layers.push_back(std::move(layer));
                }
            }
            void revert(lunar::ProjectState& project) override { project.comps.front().layers.resize(originalCount); }
            bool try_merge(const lunar::ICommand&) noexcept override { return false; }

        private:
            std::size_t originalCount{};
        };

        StudioSession session;
        session.execute(std::make_unique<AddLayers>());
        TimelineWidget timeline(session);
        timeline.resize(1260, 300);
        timeline.show();
        auto* scroll = timeline.findChild<QScrollBar*>("timeline-row-scroll");
        QVERIFY(scroll && scroll->maximum() > 40000);
        scroll->setValue(scroll->maximum());
        QTest::mouseClick(&timeline, Qt::LeftButton, Qt::NoModifier, QPoint(50, timeline.height() - 5));
        QCOMPARE(session.selectedLayer(), session.snapshot()->layers.back().id);

        QImage image(timeline.size(), QImage::Format_RGB32);
        QBENCHMARK {
            timeline.render(&image);
        }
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
    QTemporaryDir settings;
    if (!settings.isValid())
        return 1;
    app.setOrganizationName("LunarEditorTest");
    app.setApplicationName("LunarEditorTest");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    StudioTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "studio_test.moc"
