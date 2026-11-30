#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>
#include <vector>

#include "lunar/core/project.hpp"

namespace lunar {

/// One reversible project mutation. Implementations preserve the original state
/// needed by revert() when try_merge() folds a later drag update into them.
class ICommand {
public:
    virtual ~ICommand() = default;

    virtual void apply(ProjectState& project) = 0;
    virtual void revert(ProjectState& project) = 0;

    /// Fold `next` into this command without applying it. The stack has already
    /// applied `next` and enforces the 300 ms coalescing window.
    [[nodiscard]] virtual bool try_merge(const ICommand& next) noexcept = 0;
};

inline constexpr auto kCommandMergeWindow = std::chrono::milliseconds{300};
inline constexpr std::size_t kDefaultCommandHistoryLimit = 256;

/// Undo/redo stack with continuous-drag coalescing. Writers are expected on the
/// UI thread; ProjectDocument publishes a snapshot after each successful commit.
class CommandStack {
public:
    using Clock = std::chrono::steady_clock;

    explicit CommandStack(
        std::function<Clock::time_point()> clock = Clock::now,
        std::size_t max_history = kDefaultCommandHistoryLimit);

    void execute(ProjectState& project, std::unique_ptr<ICommand> command);
    [[nodiscard]] bool undo(ProjectState& project);
    [[nodiscard]] bool redo(ProjectState& project);

    void clear() noexcept;
    [[nodiscard]] std::size_t undo_size() const noexcept;
    [[nodiscard]] std::size_t redo_size() const noexcept;
    [[nodiscard]] std::size_t max_history() const noexcept;

private:
    struct Entry {
        std::unique_ptr<ICommand> command;
        Clock::time_point committed_at;
    };

    std::function<Clock::time_point()> clock_;
    std::size_t max_history_;
    std::vector<Entry> undo_;
    std::vector<Entry> redo_;
};

} // namespace lunar
