#pragma once

#include <cstdint>

namespace lunar {

/// Process-global identifier for every addressable core entity.
using EntityId = std::uint64_t;

/// Reserved value; never handed out by next_entity_id().
constexpr EntityId kInvalidEntityId = 0;

/// Returns the next process-global, nonzero, monotonically increasing id.
/// Thread-safe. Returns kInvalidEntityId only when the id space is exhausted.
[[nodiscard]] EntityId next_entity_id() noexcept;

[[nodiscard]] constexpr bool is_valid_entity_id(EntityId id) noexcept {
    return id != kInvalidEntityId;
}

} // namespace lunar
