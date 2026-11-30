#include "lunar/core/commands.hpp"

#include <stdexcept>
#include <utility>

namespace lunar {

CommandStack::CommandStack(
    std::function<Clock::time_point()> clock,
    std::size_t max_history)
    : clock_(std::move(clock)), max_history_(max_history) {
    if (!clock_) {
        throw std::invalid_argument("command clock must be callable");
    }
}

void CommandStack::execute(ProjectState& project, std::unique_ptr<ICommand> command) {
    if (!command) {
        throw std::invalid_argument("command must not be null");
    }

    const Clock::time_point now = clock_();
    command->apply(project);

    bool merged = false;
    if (!undo_.empty()) {
        const Clock::time_point previous = undo_.back().committed_at;
        merged = now >= previous
            && now - previous <= kCommandMergeWindow
            && undo_.back().command->try_merge(*command);
    }

    redo_.clear();
    if (merged) {
        undo_.back().committed_at = now;
        return;
    }

    undo_.push_back(Entry{std::move(command), now});
    while (undo_.size() > max_history_) {
        undo_.erase(undo_.begin());
    }
}

bool CommandStack::undo(ProjectState& project) {
    if (undo_.empty()) {
        return false;
    }

    const Clock::time_point now = clock_();
    undo_.back().command->revert(project);
    redo_.push_back(Entry{std::move(undo_.back().command), now});
    undo_.pop_back();
    return true;
}

bool CommandStack::redo(ProjectState& project) {
    if (redo_.empty()) {
        return false;
    }

    const Clock::time_point now = clock_();
    redo_.back().command->apply(project);
    undo_.push_back(Entry{std::move(redo_.back().command), now});
    redo_.pop_back();
    while (undo_.size() > max_history_) {
        undo_.erase(undo_.begin());
    }
    return true;
}

void CommandStack::clear() noexcept {
    undo_.clear();
    redo_.clear();
}

std::size_t CommandStack::undo_size() const noexcept {
    return undo_.size();
}

std::size_t CommandStack::redo_size() const noexcept {
    return redo_.size();
}

std::size_t CommandStack::max_history() const noexcept {
    return max_history_;
}

} // namespace lunar
