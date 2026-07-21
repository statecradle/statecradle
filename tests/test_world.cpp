#include "statecradle/world.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>

int main() {
    statecradle::World world;

    const auto id_a = world.spawn_entity();
    const auto id_b = world.spawn_entity();
    assert(id_a != id_b);
    assert(world.entities().size() == 2);

    // Entity A moves along +x at max speed; entity B gets no input and
    // should stay put.
    world.set_input(id_a, 1.0, 0.0);

    constexpr double kDt = 1.0 / 60.0;
    for (int i = 0; i < 60; ++i) { // exactly one simulated second
        world.step(kDt);
    }

    const auto& a = world.entities().at(id_a);
    const auto& b = world.entities().at(id_b);

    assert(std::fabs(a.x - 5.0) < 1e-6);
    assert(std::fabs(a.y - 0.0) < 1e-9);
    assert(std::fabs(b.x - 0.0) < 1e-9);
    assert(std::fabs(b.y - 0.0) < 1e-9);

    // Diagonal input gets normalized -- (1, 1) should move at the same
    // speed as (1, 0), not sqrt(2) times faster.
    statecradle::World diag_world;
    const auto diag_id = diag_world.spawn_entity();
    diag_world.set_input(diag_id, 1.0, 1.0);
    for (int i = 0; i < 60; ++i) diag_world.step(kDt);
    const auto& d = diag_world.entities().at(diag_id);
    const double dist = std::sqrt(d.x * d.x + d.y * d.y);
    assert(std::fabs(dist - 5.0) < 1e-6);

    world.despawn_entity(id_a);
    assert(world.entities().size() == 1);
    assert(world.entities().find(id_a) == world.entities().end());

    std::puts("test_world: PASS");
    return 0;
}