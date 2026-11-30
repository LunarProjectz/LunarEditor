#include "widgets/graph_editor.hpp"
#include "widgets/scrubbable_number_edit.hpp"
#include "workspace/session.hpp"
#include "lunar/core/evaluator.hpp"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace {

QComboBox* combo(const QWidget& graph, const QString& name)
{
    for (auto* candidate : graph.findChildren<QComboBox*>())
        if (candidate->accessibleName() == name)
            return candidate;
    return nullptr;
}

QPushButton* button(const QWidget& graph, const QString& text)
{
    for (auto* candidate : graph.findChildren<QPushButton*>())
        if (candidate->text() == text)
            return candidate;
    return nullptr;
}

class SetRovingPosition final : public lunar::ICommand {
public:
    void apply(lunar::ProjectState& project) override
    {
        auto& position = project.comps.front().layers[1].transform.position;
        before_ = position.keyframes;
        position.keyframes = {
            {0, glm::dvec3(0, 0, 0)},
            {lunar::kTicksPerSecond / 4, glm::dvec3(50, 0, 0)},
            {lunar::kTicksPerSecond, glm::dvec3(100, 0, 0)},
        };
        position.keyframes[1].roving = true;
    }

    void revert(lunar::ProjectState& project) override
    {
        project.comps.front().layers[1].transform.position.keyframes = before_;
    }

    bool try_merge(const lunar::ICommand&) noexcept override { return false; }

private:
    std::vector<lunar::Keyframe> before_;
};

void dragMove(QWidget& widget, QPoint to)
{
    QMouseEvent event(QEvent::MouseMove, QPointF(to), QPointF(widget.mapToGlobal(to)),
                      Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&widget, &event);
}

} // namespace

class StudioGraphTest final : public QObject {
    Q_OBJECT

private slots:
    void easeShortcutAndPresetOnlyEditSelectedProperty()
    {
        StudioSession session;
        QWidget window;
        GraphEditorWidget graph(session, &window);
        graph.resize(840, 320);
        window.resize(graph.size());
        window.show();
        auto* properties = combo(graph, "Animated property");
        auto* plot = graph.findChild<QWidget*>("LunarCurvePlot");
        auto* overshoot = button(graph, "Overshoot");
        QVERIFY(properties && plot && overshoot);
        properties->setCurrentText("Opacity");
        const auto before = session.snapshot();

        int shortcutCalls = 0;
        QAction shortcut(&window);
        shortcut.setShortcut(QKeySequence(Qt::Key_F9));
        window.addAction(&shortcut);
        connect(&shortcut, &QAction::triggered, &window, [&] { ++shortcutCalls; });
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        plot->setFocus();
        QTRY_COMPARE(QApplication::focusWidget(), plot);
        QTest::keyClick(plot, Qt::Key_F9);
        QCOMPARE(shortcutCalls, 0);
        const auto eased = session.snapshot();
        const auto& keys = eased->layers[1].opacity.keyframes;
        QCOMPARE(keys.front().out_interp, lunar::InterpMode::Bezier);
        QCOMPARE(keys.back().in_interp, lunar::InterpMode::Bezier);
        QCOMPARE(keys.front().out_tangent.speed, 0.0);
        QCOMPARE(keys.back().in_tangent.speed, 0.0);
        auto expected = *before;
        expected.layers[1].opacity = eased->layers[1].opacity;
        QVERIFY(*eased == expected);

        overshoot->click();
        QVERIFY(session.snapshot()->layers[1].opacity.keyframes.back().in_tangent.speed < 0.0);
        session.undo();
        QVERIFY(*session.snapshot() == *eased);
        session.undo();
        QVERIFY(*session.snapshot() == *before);
        window.setFocusPolicy(Qt::StrongFocus);
        window.setFocus();
        QTRY_COMPARE(QApplication::focusWidget(), &window);
        QTest::keyClick(&window, Qt::Key_F9);
        QCOMPARE(shortcutCalls, 1);
        QVERIFY(*session.snapshot() == *before);
    }

    void valueKeyDragCommitsOnceOnRelease()
    {
        StudioSession session;
        GraphEditorWidget graph(session);
        graph.resize(840, 320);
        graph.show();
        auto* properties = combo(graph, "Animated property");
        auto* plot = graph.findChild<QWidget*>("LunarCurvePlot");
        QVERIFY(properties && plot);
        properties->setCurrentText("Opacity");
        const auto before = session.snapshot();
        // Opacity spans 0–100. The chart leaves 13% value padding on either end.
        const QRect chart = plot->rect().adjusted(65, 13, -19, -28);
        const QPoint start(chart.right(), chart.top() + qRound(chart.height() * 13.0 / 126.0));
        QTest::mousePress(plot, Qt::LeftButton, Qt::NoModifier, start);
        dragMove(*plot, start + QPoint(-20, 12));
        const auto end = start + QPoint(-50, 24);
        dragMove(*plot, end);
        QVERIFY(session.snapshot() == before);
        QTest::mouseRelease(plot, Qt::LeftButton, Qt::NoModifier, end);
        const auto edited = session.snapshot();
        const auto& oldKey = before->layers[1].opacity.keyframes.back();
        const auto& newKey = edited->layers[1].opacity.keyframes.back();
        QVERIFY(newKey.time < oldKey.time);
        QVERIFY(std::get<double>(newKey.value) < std::get<double>(oldKey.value));
        session.undo();
        QVERIFY(*session.snapshot() == *before);
        session.redo();
        QVERIFY(*session.snapshot() == *edited);
    }

    void speedHandleChangesTangentWithoutRetime()
    {
        StudioSession session;
        GraphEditorWidget graph(session);
        graph.resize(840, 320);
        graph.show();
        auto* properties = combo(graph, "Animated property");
        auto* mode = combo(graph, "Graph mode");
        auto* plot = graph.findChild<QWidget*>("LunarCurvePlot");
        QVERIFY(properties && mode && plot);
        properties->setCurrentText("Opacity");
        mode->setCurrentText("Speed Graph");
        const auto before = session.snapshot();
        const auto original = before->layers[1].opacity;
        const QRect chart = plot->rect().adjusted(65, 13, -19, -28);
        const QPoint start(chart.left() + chart.width() / 3,
                           chart.top() + qRound(chart.height() * 13.0 / 126.0));
        const auto end = start + QPoint(35, 24);
        QTest::mousePress(plot, Qt::LeftButton, Qt::NoModifier, start);
        dragMove(*plot, end);
        QVERIFY(session.snapshot() == before);
        QTest::mouseRelease(plot, Qt::LeftButton, Qt::NoModifier, end);

        const auto edited = session.snapshot()->layers[1].opacity;
        QCOMPARE(edited.keyframes.front().time, original.keyframes.front().time);
        QCOMPARE(edited.keyframes.front().out_interp, lunar::InterpMode::Bezier);
        QVERIFY(edited.keyframes.front().out_tangent.influence > 1.0 / 3.0);
        QVERIFY(edited.keyframes.front().out_tangent.speed > 0);
        QVERIFY(edited.keyframes.back() == original.keyframes.back());
        session.undo();
        QVERIFY(*session.snapshot() == *before);
    }

    void rovingDragUsesResolvedTimeAndKeepsStoredTime()
    {
        StudioSession session;
        session.execute(std::make_unique<SetRovingPosition>());
        GraphEditorWidget graph(session);
        graph.resize(840, 320);
        graph.show();
        auto* properties = combo(graph, "Animated property");
        auto* plot = graph.findChild<QWidget*>("LunarCurvePlot");
        QVERIFY(properties && plot);
        properties->setCurrentText("Position");
        const auto before = session.snapshot();
        const auto original = before->layers[1].transform.position;
        const auto resolved = lunar::resolve_roving_times(original);
        QCOMPARE(resolved.times[1], lunar::kTicksPerSecond / 2);

        const QRect chart = plot->rect().adjusted(65, 13, -19, -28);
        const auto start = chart.center();
        const auto end = start + QPoint(30, -20);
        QTest::mousePress(plot, Qt::LeftButton, Qt::NoModifier, start);
        QCOMPARE(session.playhead(), resolved.times[1]);
        dragMove(*plot, end);
        QTest::mouseRelease(plot, Qt::LeftButton, Qt::NoModifier, end);
        const auto edited = session.snapshot()->layers[1].transform.position;
        const auto& key = edited.keyframes[1];
        QVERIFY(key.roving);
        QCOMPARE(key.time, original.keyframes[1].time);
        QVERIFY(std::get<glm::dvec3>(key.value).x > 50);
        QCOMPARE(std::get<glm::dvec3>(key.value).y, 0.0);
        const auto resolvedAfter = lunar::resolve_roving_times(edited).times[1];
        QCOMPARE(session.playhead(), resolvedAfter);
        session.undo();
        QVERIFY(*session.snapshot() == *before);
    }

    void typedAndScrubbedCubicsPersist()
    {
        QTemporaryDir storage;
        QVERIFY(storage.isValid());
        const auto previousFormat = QSettings::defaultFormat();
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, storage.path());
        QCoreApplication::setOrganizationName("LunarGraphTest");
        QCoreApplication::setApplicationName("GraphPresets");

        StudioSession session;
        {
            GraphEditorWidget graph(session);
            graph.resize(840, 320);
            graph.show();
            auto* save = button(graph, "Save");
            QVERIFY(save);
            const auto controls = graph.findChildren<ScrubbableNumberEdit*>();
            QCOMPARE(controls.size(), 4);
            auto* field = controls[1];
            auto* line = field->findChild<QLineEdit*>();
            QVERIFY(line);
            field->setLocale(QLocale::c());
            line->selectAll();
            QTest::keyClicks(line, "0.625");
            QTest::keyClick(line, Qt::Key_Return);
            QCOMPARE(field->value(), 0.625);
            QSignalSpy finished(field, &ScrubbableNumberEdit::scrubFinished);
            const auto start = line->rect().center();
            const auto end = start + QPoint(20, 0);
            QTest::mousePress(line, Qt::LeftButton, Qt::NoModifier, start);
            dragMove(*line, end);
            QTest::mouseRelease(line, Qt::LeftButton, Qt::NoModifier, end);
            QCOMPARE(finished.size(), 1);
            QCOMPARE(field->value(), 0.825);
            save->click();
        }

        GraphEditorWidget reopened(session);
        auto* saved = combo(reopened, "Saved cubic presets");
        QVERIFY(saved);
        QCOMPARE(saved->count(), 2);
        const auto cubic = saved->itemData(1).toList();
        QCOMPARE(cubic.size(), 4);
        QCOMPARE(cubic[1].toDouble(), 0.825);
        QSettings::setDefaultFormat(previousFormat);
    }
};

QTEST_MAIN(StudioGraphTest)
#include "studio_graph_test.moc"
