#pragma once

#include <memory>

#include "lunar/core/commands.hpp"
#include "lunar/core/project.hpp"

namespace lunar {

/// Immutable render-facing snapshot. ProjectDocument publishes a copy of the
/// active CompState after every successful mutation.
using SceneSnapshot = CompState;
using SceneSnapshotPtr = std::shared_ptr<const SceneSnapshot>;

/// UI-thread owner of project mutations and render-thread snapshot publication.
/// Project access is confined to the writer thread; snapshot() uses atomic
/// shared-pointer operations and never takes the command-stack lock.
class ProjectDocument {
public:
    ProjectDocument() = default;
    explicit ProjectDocument(ProjectState project, EntityId active_comp_id = kInvalidEntityId);

    void execute(std::unique_ptr<ICommand> command);
    [[nodiscard]] bool undo();
    [[nodiscard]] bool redo();

    void replace_project(ProjectState project, EntityId active_comp_id = kInvalidEntityId);
    [[nodiscard]] bool set_active_comp(EntityId comp_id);

    [[nodiscard]] const ProjectState& project() const noexcept;
    [[nodiscard]] EntityId active_comp_id() const noexcept;
    [[nodiscard]] SceneSnapshotPtr snapshot() const;

private:
    void publish_snapshot();

    ProjectState project_;
    EntityId active_comp_id_{kInvalidEntityId};
    CommandStack commands_;
    SceneSnapshotPtr snapshot_;
};

} // namespace lunar
