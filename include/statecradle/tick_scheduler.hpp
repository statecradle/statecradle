#pragma once

#include <chrono>
#include <cstdint>
#include <functional>

namespace statecradle {

using Clock = std::chrono::steady_clock;
using Duration = std::chrono::duration<double>;

// Passed to the simulation callback on every fixed step. tick_index is the
// deterministic step counter -- it advances by exactly one every step,
// regardless of how much wall-clock time actually elapsed. This is what
// makes replay, lockstep, and state hashing possible later: two runs that
// receive the same inputs at the same tick_index produce the same state.
struct TickContext {
    std::uint64_t tick_index;
    double fixed_dt;
    double sim_time; // tick_index * fixed_dt, i.e. simulated seconds since start
};

class TickScheduler {
public:
    using StepFn = std::function<void(const TickContext&)>;

    TickScheduler(double tick_rate_hz, StepFn on_step);

    // Blocking call. Runs fixed steps until should_stop() returns true.
    void run(const std::function<bool()>& should_stop);

    // Advances exactly one fixed step, bypassing the accumulator. Useful for
    // deterministic replay/tests where you want to drive ticks manually.
    void step_once();

    std::uint64_t tick_count() const noexcept { return tick_count_; }
    double fixed_dt() const noexcept { return fixed_dt_; }

private:
    double fixed_dt_;
    StepFn on_step_;
    std::uint64_t tick_count_ = 0;
    double accumulator_ = 0.0;

    // Clamp applied to measured frame_time before it's added to the
    // accumulator. Without this, a debugger pause, VM stall, or GC pause
    // produces a huge frame_time, and the inner while-loop tries to "catch
    // up" by running thousands of steps back-to-back, which stalls the
    // process further and produces more backlog next frame -- the classic
    // spiral of death in fixed-timestep loops.
    static constexpr double kMaxFrameTime = 0.25;
};

} // namespace statecradle
