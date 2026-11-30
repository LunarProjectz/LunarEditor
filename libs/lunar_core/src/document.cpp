#include "lunar/core/document.hpp"

#include <utility>

namespace lunar {

ProjectDocument::ProjectDocument(ProjectState project, EntityId active_comp_id)
    : project_(std::move(project)), active_comp_id_(active_comp_id) {
    publish_snapshot();
}

void ProjectDocument::execute(std::unique_ptr<ICommand> command) {
    commands_.execute(project_, std::move(command));
    publish_snapshot();
}

bool ProjectDocument::undo() {
    if (!commands_.undo(project_)) {
        return false;
    }
    publish_snapshot();
    return true;
}

bool ProjectDocument::redo() {
    if (!commands_.redo(project_)) {
        return false;
    }
    publish_snapshot();
    return true;
}

void ProjectDocument::replace_project(
    ProjectState project,
    EntityId active_comp_id) {
    project_ = std::move(project);
    active_comp_id_ = active_comp_id;
    commands_.clear();
    publish_snapshot();
}

bool ProjectDocument::set_active_comp(EntityId comp_id) {
    if (!is_valid_entity_id(comp_id)) {
        return false;
    }
    for (const auto& comp : project_.comps) {
        if (comp.id == comp_id) {
            active_comp_id_ = comp_id;
            publish_snapshot();
            return true;
        }
    }
    return false;
}

const ProjectState& ProjectDocument::project() const noexcept {
    return project_;
}

EntityId ProjectDocument::active_comp_id() const noexcept {
    return active_comp_id_;
}

SceneSnapshotPtr ProjectDocument::snapshot() const {
    return std::atomic_load(&snapshot_);
}

void ProjectDocument::publish_snapshot() {
    SceneSnapshotPtr next;
    for (const auto& comp : project_.comps) {
        if (comp.id == active_comp_id_) {
            next = std::make_shared<const SceneSnapshot>(comp);
            break;
        }
    }
    std::atomic_store(&snapshot_, std::move(next));
}

} // namespace lunar
