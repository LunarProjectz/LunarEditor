#pragma once

#include "lunar/core/time.hpp"

#include <QRect>
#include <QWidget>

#include <memory>
#include <utility>

class StudioSession;

class TimelineWidget final : public QWidget {
    Q_OBJECT

public:
    explicit TimelineWidget(StudioSession& session, QWidget* parent = nullptr);
    ~TimelineWidget() override;

    void resetColumns();
    void setSearchFilter(const QString& text);
    void setGraphWidget(QWidget* graphWidget);
    void setGraphVisible(bool visible);
    [[nodiscard]] bool isGraphVisible() const;

    void setViewRange(lunar::TimeTicks start, lunar::TimeTicks end);
    [[nodiscard]] std::pair<lunar::TimeTicks, lunar::TimeTicks> viewRange() const;
    void zoomTimeline(double factor, double anchorFraction = 0.5);

    // Geometry inspection helpers (for synchronized Graph Editor & automated interaction tests)
    [[nodiscard]] QRect layerCellRect(int layerIndex, int columnIndex) const;
    [[nodiscard]] QRect trackAreaRect() const;
    [[nodiscard]] QRect rulerAreaRect() const;
    [[nodiscard]] int timeToX(lunar::TimeTicks time) const;
    [[nodiscard]] int columnDividerX(int columnIndex) const;
    [[nodiscard]] int layerCount() const;
    [[nodiscard]] int displayedRowCount() const;
    void toggleLayerExpanded(int layerIndex);
    [[nodiscard]] bool isLayerExpanded(int layerIndex) const;

signals:
    void viewRangeChanged(lunar::TimeTicks start, lunar::TimeTicks end);
    void graphVisibleChanged(bool visible);
    void trackSplitChanged(int splitX);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
