#include <catch2/catch_test_macros.hpp>

#include "lunar/core/document.hpp"

#include <atomic>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

namespace {

using lunar::EntityId;
using lunar::ICommand;
using lunar::ProjectDocument;
using lunar::ProjectState;

class SetCompNameCommand final : public ICommand {
public:
    SetCompNameCommand(EntityId id, std::string name)
        : id_(id), name_(std::move(name)) {}

    void apply(ProjectState& project) override {
        auto& comp = find_comp(project, id_);
        if (!has_original_) {
            original_ = comp.name;
            has_original_ = true;
        }
        comp.name = name_;
    }

    void revert(ProjectState& project) override {
        find_comp(project, id_).name = original_;
    }

    bool try_merge(const ICommand&) noexcept override {
        return false;
    }

private:
    static lunar::CompState& find_comp(ProjectState& project, EntityId id) {
        for (auto& comp : project.comps) {
            if (comp.id == id) {
                return comp;
            }
        }
        throw std::invalid_argument("comp not found");
    }

    EntityId id_;
    std::string name_;
    std::string original_;
    bool has_original_{false};
};

class SetCompSizeCommand final : public ICommand {
public:
    explicit SetCompSizeCommand(std::int32_t size) : size_(size) {}

    void apply(ProjectState& project) override {
        auto& comp = project.comps.front();
        if (!has_original_) {
            original_ = comp.width;
            has_original_ = true;
        }
        comp.width = size_;
        comp.height = size_;
    }

    void revert(ProjectState& project) override {
        auto& comp = project.comps.front();
        comp.width = original_;
        comp.height = original_;
    }

    bool try_merge(const ICommand&) noexcept override {
        return false;
    }

private:
    std::int32_t size_;
    std::int32_t original_{0};
    bool has_original_{false};
};

[[nodiscard]] ProjectState make_project() {
    ProjectState project;
    project.comps.emplace_back();
    project.comps.emplace_back();
    project.comps[0].name = "First";
    project.comps[1].name = "Second";
    return project;
}

} // namespace

TEST_CASE("Document starts without an active snapshot", "[core][document]") {
    const ProjectDocument document;
    REQUIRE(document.active_comp_id() == lunar::kInvalidEntityId);
    REQUIRE(document.snapshot() == nullptr);
}

TEST_CASE("Replacing a project publishes an immutable comp copy", "[core][document]") {
    ProjectState project = make_project();
    const EntityId first_id = project.comps[0].id;
    ProjectDocument document(std::move(project), first_id);

    const auto snapshot = document.snapshot();
    REQUIRE(snapshot != nullptr);
    REQUIRE(snapshot->name == "First");
    REQUIRE(snapshot.get() != &document.project().comps[0]);
    REQUIRE(snapshot->name == "First");
}

TEST_CASE("Execute publishes after the command commits", "[core][document]") {
    ProjectState project = make_project();
    const EntityId first_id = project.comps[0].id;
    ProjectDocument document(std::move(project), first_id);
    const auto before = document.snapshot();

    document.execute(std::make_unique<SetCompNameCommand>(first_id, "Updated"));
    const auto after = document.snapshot();

    REQUIRE(before->name == "First");
    REQUIRE(after->name == "Updated");
    REQUIRE(document.project().comps[0].name == "Updated");
}

TEST_CASE("Undo and redo republish snapshots", "[core][document]") {
    ProjectState project = make_project();
    const EntityId first_id = project.comps[0].id;
    ProjectDocument document(std::move(project), first_id);

    document.execute(std::make_unique<SetCompNameCommand>(first_id, "Updated"));
    REQUIRE(document.snapshot()->name == "Updated");

    REQUIRE(document.undo());
    REQUIRE(document.snapshot()->name == "First");

    REQUIRE(document.redo());
    REQUIRE(document.snapshot()->name == "Updated");
}

TEST_CASE("Active comp selection validates and republishes", "[core][document]") {
    ProjectState project = make_project();
    const EntityId first_id = project.comps[0].id;
    const EntityId second_id = project.comps[1].id;
    ProjectDocument document(std::move(project), first_id);

    REQUIRE_FALSE(document.set_active_comp(999'999));
    REQUIRE(document.active_comp_id() == first_id);
    REQUIRE(document.snapshot()->name == "First");

    REQUIRE(document.set_active_comp(second_id));
    REQUIRE(document.active_comp_id() == second_id);
    REQUIRE(document.snapshot()->name == "Second");
}

TEST_CASE("Concurrent snapshot readers never observe partial comp updates", "[core][document]") {
    ProjectState project = make_project();
    const EntityId first_id = project.comps[0].id;
    project.comps[0].width = 64;
    project.comps[0].height = 64;
    ProjectDocument document(std::move(project), first_id);

    std::atomic<bool> done{false};
    std::atomic<bool> consistent{true};
    std::thread reader([&] {
        while (!done.load(std::memory_order_acquire)) {
            const auto snapshot = document.snapshot();
            if (snapshot != nullptr && snapshot->width != snapshot->height) {
                consistent.store(false, std::memory_order_release);
            }
        }
    });

    for (std::int32_t size = 65; size < 165; ++size) {
        document.execute(std::make_unique<SetCompSizeCommand>(size));
    }
    done.store(true, std::memory_order_release);
    reader.join();

    REQUIRE(consistent.load(std::memory_order_acquire));
    REQUIRE(document.snapshot()->width == 164);
    REQUIRE(document.snapshot()->height == 164);
}
