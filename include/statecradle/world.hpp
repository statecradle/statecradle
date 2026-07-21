#pragma once

#include <cstdint>
#include <unordered_map>

namespace statecradle {

using EntityId = std::uint64_t;

struct Entity {
    EntityId id;
    double x = 0.0;
    double y = 0.0;
    double vx = 0.0;
    double vy = 0.0;
};

// The authoritative simulation state. Owned and mutated exclusively by the
// tick thread -- nothing in here is synchronized, because nothing outside
// the tick callback should ever touch it. Transport events get drained and
// applied at the top of each tick (see main.cpp), and that's the only path
// in.
//
// A note on "deterministic": this gives you tick-for-tick repeatability on
// a single authoritative server -- the same sequence of inputs at the same
// tick indices always produces the same resulting state on that machine.
// It does NOT give you bit-identical results across different CPUs/
// compilers/platforms, which is a much higher bar (consistent rounding,
// no fused-multiply-add divergence, etc.) that only matters if you're
// doing client-side rollback/replay validation against a different binary.
// This project doesn't need that bar yet; if it ever does, it's a
// deliberate future change to this class, not an accident waiting to
// happen in it.
class World {
public:
    EntityId spawn_entity();
    void despawn_entity(EntityId id);

    // Sets desired velocity for an entity from a raw (dx, dy) direction,
    // normalized and scaled to a fixed max speed. This is a velocity SET,
    // not an impulse/force accumulation -- the simplest possible movement
    // model, good enough to prove the input -> simulate -> broadcast loop.
    // A proper acceleration/friction/collision model is a refinement to
    // this function's body, not a change to the seam around it.
    void set_input(EntityId id, double dx, double dy);

    void step(double dt);

    const std::unordered_map<EntityId, Entity>& entities() const { return entities_; }

private:
    std::unordered_map<EntityId, Entity> entities_;
    EntityId next_entity_id_ = 1;

    static constexpr double kMaxSpeed = 5.0; // world units per second
};

} // namespace statecradle