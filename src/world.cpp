#include "statecradle/world.hpp"

#include <cmath>

namespace statecradle {

EntityId World::spawn_entity() {
    const EntityId id = next_entity_id_++;
    entities_[id] = Entity{id, 0.0, 0.0, 0.0, 0.0};
    return id;
}

void World::despawn_entity(EntityId id) { entities_.erase(id); }

void World::set_input(EntityId id, double dx, double dy) {
    auto it = entities_.find(id);
    if (it == entities_.end()) return;

    const double len = std::sqrt(dx * dx + dy * dy);
    if (len > 1e-9) {
        dx /= len;
        dy /= len;
    } else {
        dx = 0.0;
        dy = 0.0;
    }
    it->second.vx = dx * kMaxSpeed;
    it->second.vy = dy * kMaxSpeed;
}

void World::step(double dt) {
    for (auto& [id, e] : entities_) {
        (void)id;
        e.x += e.vx * dt;
        e.y += e.vy * dt;
    }
}

} // namespace statecradle