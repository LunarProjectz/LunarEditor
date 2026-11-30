#pragma once

#include <memory>

#include <QWidget>

class StudioSession;

class TimelineWidget final : public QWidget {
public:
    explicit TimelineWidget(StudioSession& session, QWidget* parent = nullptr);
    ~TimelineWidget() override;

    void resetColumns();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
