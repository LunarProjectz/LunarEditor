#include "widgets.hpp"

#include "graph_editor.hpp"

#include <QHBoxLayout>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

QWidget* makeTimelinePanel(StudioSession& session)
{
    auto* panel = new QWidget;
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* pages = new QStackedWidget(panel);
    pages->addWidget(makeTimeline(session));
    pages->addWidget(new GraphEditorWidget(session, pages));

    auto* toolbar = new QHBoxLayout;
    toolbar->setContentsMargins(8, 2, 8, 2);
    auto* tracks = new QToolButton(panel);
    tracks->setText(tracks->tr("Timeline"));
    tracks->setCheckable(true);
    tracks->setChecked(true);
    auto* graph = new QToolButton(panel);
    graph->setText(graph->tr("Graph Editor"));
    graph->setObjectName("timeline-graph-toggle");
    graph->setCheckable(true);
    toolbar->addWidget(tracks);
    toolbar->addWidget(graph);
    toolbar->addStretch();
    layout->addLayout(toolbar);
    layout->addWidget(pages, 1);

    const auto setGraph = [pages, tracks, graph](bool visible) {
        graph->setChecked(visible);
        tracks->setChecked(!visible);
        pages->setCurrentIndex(visible ? 1 : 0);
    };
    QObject::connect(graph, &QToolButton::clicked, panel, setGraph);
    QObject::connect(tracks, &QToolButton::clicked, panel, [setGraph] { setGraph(false); });
    return panel;
}
