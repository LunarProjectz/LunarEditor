#pragma once

#include <memory>

#include <QWidget>

class StudioSession;

class GraphEditorWidget final : public QWidget {
public:
    explicit GraphEditorWidget(StudioSession& session, QWidget* parent = nullptr);
    ~GraphEditorWidget() override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
