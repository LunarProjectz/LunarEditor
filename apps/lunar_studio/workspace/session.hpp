#pragma once

#include "lunar/core/document.hpp"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <memory>
#include <vector>

class StudioSession final : public QObject {
    Q_OBJECT

public:
    using ProjectSnapshotPtr = std::shared_ptr<const lunar::ProjectState>;

    enum class Reveal { None, Position, Scale, Rotation, Opacity, Anchor, Animated, Modified, Masks, Effects };

    enum class Tool { Select, Hand, Zoom, Rotate, Anchor, Camera, Shape, Pen, Text };

    enum class AlignOp { Left, CenterH, Right, Top, CenterV, Bottom };

    enum class EaseKind { EasyEase, EasyEaseIn, EasyEaseOut, Linear, Hold, AutoBezier };

    explicit StudioSession(QObject* parent = nullptr);

    // UI-thread session state. Both comp and project asset snapshots are immutable
    // and safe to consume on the viewport render worker thread.
    [[nodiscard]] const lunar::ProjectDocument& document() const { return document_; }
    [[nodiscard]] lunar::SceneSnapshotPtr snapshot() const { return document_.snapshot(); }
    [[nodiscard]] ProjectSnapshotPtr projectSnapshot() const;
    [[nodiscard]] lunar::EntityId selectedLayer() const { return selectedLayer_; }
    [[nodiscard]] const std::vector<lunar::EntityId>& selectedLayers() const { return selectedLayers_; }
    [[nodiscard]] bool isLayerSelected(lunar::EntityId id) const;
    [[nodiscard]] lunar::EntityId selectedProperty() const { return selectedProperty_; }
    [[nodiscard]] lunar::TimeTicks playhead() const { return playhead_; }
    [[nodiscard]] Reveal reveal() const { return reveal_; }
    [[nodiscard]] bool playing() const { return timer_.isActive(); }
    [[nodiscard]] Tool activeTool() const { return activeTool_; }
    [[nodiscard]] bool snapping() const { return snapping_; }
    [[nodiscard]] bool loopPlayback() const { return loopPlayback_; }

    void openComposition(lunar::EntityId id);
    void selectLayer(lunar::EntityId id);
    void selectLayers(std::vector<lunar::EntityId> ids, lunar::EntityId primary = lunar::kInvalidEntityId);
    void toggleLayerSelection(lunar::EntityId id);
    void selectProperty(lunar::EntityId layerId, lunar::EntityId propertyId);
    void seek(lunar::TimeTicks time);
    void seekExact(lunar::TimeTicks time);
    void stepFrames(std::int64_t deltaFrames);
    void jumpToWorkAreaEdge(bool end);
    void jumpToKeyframe(bool next);
    void toggleReveal(Reveal reveal);
    void togglePlayback();
    void setLoopPlayback(bool loop);
    void setActiveTool(Tool tool);
    void setSnapping(bool enabled);
    void setWorkArea(bool start);
    void toggleLayerSwitch(int column);
    void toggleLayerSolo(lunar::EntityId id);
    void toggleLayerLock(lunar::EntityId id);
    void easyEase();
    void applyEaseToSelected(EaseKind kind);
    void duplicateLayer();
    void deleteSelectedLayers();
    void reorderLayer(int fromRow, int toRow);
    void addLayer(lunar::LayerKind kind);
    void createNewComposition();
    void alignSelectedLayers(AlignOp op);
    void splitLayer();
    void precompose();
    void execute(std::unique_ptr<lunar::ICommand> command);
    void undo();
    void redo();

signals:
    void sceneChanged();
    void selectionChanged();
    void propertySelectionChanged();
    void timeChanged();
    void revealChanged();
    void playbackChanged();
    void toolChanged();
    void snappingChanged();

private:
    void publish();
    void publishProjectSnapshot();
    void replaceComposition(lunar::CompState comp, std::optional<lunar::CompState> added = {});
    void advance();

    lunar::ProjectDocument document_;
    ProjectSnapshotPtr projectSnapshot_;
    lunar::EntityId selectedLayer_{};
    std::vector<lunar::EntityId> selectedLayers_;
    lunar::EntityId selectedProperty_{};
    lunar::TimeTicks playhead_{};
    Reveal reveal_{Reveal::None};
    Tool activeTool_{Tool::Select};
    bool snapping_{true};
    bool loopPlayback_{true};
    QTimer timer_;
    QElapsedTimer clock_;
    lunar::TimeTicks playbackOrigin_{};
};
