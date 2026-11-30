#include "lunar/core/entity_id.hpp"

#include <atomic>
#include <limits>

namespace lunar {
namespace {

/// Last handed-out id. Starts at 0 so the first id is 1.
std::atomic<EntityId> g_last_issued{kInvalidEntityId};

} // namespace

EntityId next_entity_id() noexcept {
    EntityId current = g_last_issued.load(std::memory_order_relaxed);
    for (;;) {
        if (current == std::numeric_limits<EntityId>::max()) {
            return kInvalidEntityId;
        }
        if (g_last_issued.compare_exchange_weak(
                current,
                current + 1,
                std::memory_order_relaxed,
                std::memory_order_relaxed)) {
            return current + 1;
        }
    }
}

} // namespace lunar
