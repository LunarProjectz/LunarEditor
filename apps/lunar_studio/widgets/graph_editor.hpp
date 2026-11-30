#pragma once

#include "lunar/core/graph_curve.hpp"
#include "lunar/core/time.hpp"

#include <QWidget>

#include <memory>

class StudioSession;

class GraphEditorWidget final : public QWidget {
    Q_OBJECT

public:
    explicit GraphEditorWidget(StudioSession& session, QWidget* parent = nullptr, bool embedded = false);
    ~GraphEditorWidget() override;

    void setEmbeddedMode(bool embedded);
    [[nodiscard]] bool isEmbeddedMode() const;

    void setExternalTimeRange(lunar::TimeTicks start, lunar::TimeTicks end);
    void setGraphMode(lunar::GraphMode mode);
    [[nodiscard]] lunar::GraphMode graphMode() const;
    void setShowReferenceGraph(bool show);
    [[nodiscard]] bool showReferenceGraph() const;
    void setAutoZoomHeight(bool enabled);
    [[nodiscard]] bool autoZoomHeight() const;
    void fitSelectedKeyframes();
    void fitAllCurves();

signals:
    void timeRangeRequested(lunar::TimeTicks start, lunar::TimeTicks end);
    void graphModeChanged(lunar::GraphMode mode);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
