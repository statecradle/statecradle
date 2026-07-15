#include "statecradle/tick_scheduler.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

int main() {
    std::vector<double> sim_times;

    statecradle::TickScheduler scheduler(
        60.0, [&](const statecradle::TickContext& ctx) {
            sim_times.push_back(ctx.sim_time);
        });

    // Drive 120 fixed steps manually -- no wall-clock involved, so this is
    // exactly reproducible regardless of what machine or how loaded it is.
    for (int i = 0; i < 120; ++i) {
        scheduler.step_once();
    }

    assert(scheduler.tick_count() == 120);
    assert(sim_times.size() == 120);
    assert(std::fabs(sim_times[0] - 0.0) < 1e-9);
    assert(std::fabs(sim_times[60] - 1.0) < 1e-9);
    assert(std::fabs(sim_times[119] - (119.0 / 60.0)) < 1e-9);

    std::puts("test_tick_scheduler: PASS");
    return 0;
}
