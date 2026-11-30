#pragma once

#include "lunar/core/document.hpp"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <memory>

class StudioSession final : public QObject {
    Q_OBJECT

public:
    using ProjectSnapshotPtr = std::shared_ptr<const lunar::ProjectState>;

    enum class Reveal { None, Position, Scale, Rotation, Opacity, Anchor, Animated, Modified, Masks, Effects };

    explicit StudioSession(QObject* parent = nullptr);

    // UI-thread session state. Both comp and project asset snapshots are immutable
    // and safe to consume on the viewport render worker thread.
    [[nodiscard]] const lunar::ProjectDocument& document() const { return document_; }
    [[nodiscard]] lunar::SceneSnapshotPtr snapshot() const { return document_.snapshot(); }
    [[nodiscard]] ProjectSnapshotPtr projectSnapshot() const;
    [[nodiscard]] lunar::EntityId selectedLayer() const { return selectedLayer_; }
    [[nodiscard]] lunar::TimeTicks playhead() const { return playhead_; }
    [[nodiscard]] Reveal reveal() const { return reveal_; }
    [[nodiscard]] bool playing() const { return timer_.isActive(); }

    void openComposition(lunar::EntityId id);
    void selectLayer(lunar::EntityId id);
    void seek(lunar::TimeTicks time);
    void seekExact(lunar::TimeTicks time);
    void toggleReveal(Reveal reveal);
    void togglePlayback();
    void setWorkArea(bool start);
    void toggleLayerSwitch(int column);
    void easyEase();
    void splitLayer();
    void precompose();
    void execute(std::unique_ptr<lunar::ICommand> command);
    void undo();
    void redo();

signals:
    void sceneChanged();
    void selectionChanged();
    void timeChanged();
    void revealChanged();
    void playbackChanged();

private:
    void publish();
    void publishProjectSnapshot();
    void replaceComposition(lunar::CompState comp, std::optional<lunar::CompState> added = {});
    void advance();

    lunar::ProjectDocument document_;
    ProjectSnapshotPtr projectSnapshot_;
    lunar::EntityId selectedLayer_{};
    lunar::TimeTicks playhead_{};
    Reveal reveal_{Reveal::None};
    QTimer timer_;
    QElapsedTimer clock_;
    lunar::TimeTicks playbackOrigin_{};
};
