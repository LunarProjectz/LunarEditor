#include <catch2/catch_test_macros.hpp>

#include "lunar/core/commands.hpp"

#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

using lunar::CommandStack;
using lunar::ICommand;
using lunar::ProjectState;
using lunar::TimeTicks;

class SetCompNameCommand final : public ICommand {
public:
    SetCompNameCommand(lunar::EntityId comp_id, std::string new_name)
        : comp_id_(comp_id), new_name_(std::move(new_name)) {}

    void apply(ProjectState& project) override {
        auto& comp = find_comp(project, comp_id_);
        if (old_name_.empty()) {
            old_name_ = comp.name;
        }
        comp.name = new_name_;
    }

    void revert(ProjectState& project) override {
        find_comp(project, comp_id_).name = old_name_;
    }

    bool try_merge(const ICommand& next) noexcept override {
        const auto* update = dynamic_cast<const SetCompNameCommand*>(&next);
        if (update == nullptr || update->comp_id_ != comp_id_) {
            return false;
        }
        new_name_ = update->new_name_;
        return true;
    }

private:
    static lunar::CompState& find_comp(ProjectState& project, lunar::EntityId id) {
        for (auto& comp : project.comps) {
            if (comp.id == id) {
                return comp;
            }
        }
        throw std::invalid_argument("comp not found");
    }

    lunar::EntityId comp_id_;
    std::string new_name_;
    std::string old_name_;
};

class FailingCommand final : public ICommand {
public:
    void apply(ProjectState&) override {
        throw std::runtime_error("apply failed");
    }
    void revert(ProjectState&) override {}
    bool try_merge(const ICommand&) noexcept override {
        return false;
    }
};

[[nodiscard]] std::unique_ptr<ICommand> rename(
    lunar::EntityId id,
    std::string name) {
    return std::make_unique<SetCompNameCommand>(id, std::move(name));
}

[[nodiscard]] ProjectState make_project() {
    ProjectState project;
    project.comps.emplace_back();
    project.comps.emplace_back();
    project.comps[0].name = "First";
    project.comps[1].name = "Second";
    return project;
}

} // namespace

TEST_CASE("Commands undo and redo", "[core][commands]") {
    ProjectState project = make_project();
    const auto first_id = project.comps[0].id;
    CommandStack stack;

    stack.execute(project, rename(first_id, "Renamed"));
    REQUIRE(project.comps[0].name == "Renamed");
    REQUIRE(stack.undo_size() == 1);

    REQUIRE(stack.undo(project));
    REQUIRE(project.comps[0].name == "First");
    REQUIRE(stack.undo_size() == 0);
    REQUIRE(stack.redo_size() == 1);

    REQUIRE(stack.redo(project));
    REQUIRE(project.comps[0].name == "Renamed");
    REQUIRE(stack.redo_size() == 0);
}

TEST_CASE("A new command clears redo history", "[core][commands]") {
    ProjectState project = make_project();
    const auto first_id = project.comps[0].id;
    CommandStack stack;

    stack.execute(project, rename(first_id, "One"));
    REQUIRE(stack.undo(project));
    REQUIRE(stack.redo_size() == 1);

    stack.execute(project, rename(first_id, "Two"));
    REQUIRE(project.comps[0].name == "Two");
    REQUIRE(stack.redo_size() == 0);
    REQUIRE_FALSE(stack.redo(project));
}

TEST_CASE("Continuous drag updates coalesce within 300 ms", "[core][commands]") {
    ProjectState project = make_project();
    const auto first_id = project.comps[0].id;
    CommandStack::Clock::time_point now{};
    CommandStack stack([&now] { return now; });

    stack.execute(project, rename(first_id, "Drag 1"));
    now += std::chrono::milliseconds{299};
    stack.execute(project, rename(first_id, "Drag 2"));
    now += std::chrono::milliseconds{299};
    stack.execute(project, rename(first_id, "Drag 3"));

    REQUIRE(project.comps[0].name == "Drag 3");
    REQUIRE(stack.undo_size() == 1);
    REQUIRE(stack.undo(project));
    REQUIRE(project.comps[0].name == "First");
}

TEST_CASE("Commands outside the merge window stay separate", "[core][commands]") {
    ProjectState project = make_project();
    const auto first_id = project.comps[0].id;
    CommandStack::Clock::time_point now{};
    CommandStack stack([&now] { return now; });

    stack.execute(project, rename(first_id, "First update"));
    now += std::chrono::milliseconds{301};
    stack.execute(project, rename(first_id, "Second update"));

    REQUIRE(stack.undo_size() == 2);
    REQUIRE(stack.undo(project));
    REQUIRE(project.comps[0].name == "First update");
    REQUIRE(stack.undo(project));
    REQUIRE(project.comps[0].name == "First");
}

TEST_CASE("Merge rejects different targets", "[core][commands]") {
    ProjectState project = make_project();
    CommandStack::Clock::time_point now{};
    CommandStack stack([&now] { return now; });

    stack.execute(project, rename(project.comps[0].id, "First update"));
    now += std::chrono::milliseconds{1};
    stack.execute(project, rename(project.comps[1].id, "Second update"));

    REQUIRE(stack.undo_size() == 2);
}

TEST_CASE("History limit drops the oldest entry", "[core][commands]") {
    ProjectState project = make_project();
    const auto first_id = project.comps[0].id;
    CommandStack::Clock::time_point now{};
    CommandStack stack([&now] { return now; }, 1);

    stack.execute(project, rename(first_id, "One"));
    now += std::chrono::milliseconds{301};
    stack.execute(project, rename(first_id, "Two"));

    REQUIRE(stack.max_history() == 1);
    REQUIRE(stack.undo_size() == 1);
    REQUIRE(stack.undo(project));
    REQUIRE(project.comps[0].name == "One");
    REQUIRE_FALSE(stack.undo(project));
}

TEST_CASE("Failed commands leave history unchanged", "[core][commands]") {
    ProjectState project = make_project();
    CommandStack stack;

    REQUIRE_THROWS_AS(
        stack.execute(project, std::make_unique<FailingCommand>()),
        std::runtime_error);
    REQUIRE(stack.undo_size() == 0);
    REQUIRE(stack.redo_size() == 0);
}

TEST_CASE("Null commands are rejected", "[core][commands]") {
    ProjectState project = make_project();
    CommandStack stack;

    REQUIRE_THROWS_AS(stack.execute(project, nullptr), std::invalid_argument);
    REQUIRE(stack.undo_size() == 0);
}

TEST_CASE("Clear resets both histories", "[core][commands]") {
    ProjectState project = make_project();
    const auto first_id = project.comps[0].id;
    CommandStack stack;

    stack.execute(project, rename(first_id, "One"));
    REQUIRE(stack.undo(project));
    stack.clear();

    REQUIRE(stack.undo_size() == 0);
    REQUIRE(stack.redo_size() == 0);
}
