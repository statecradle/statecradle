#include "statecradle/tick_scheduler.hpp"

#include <algorithm>
#include <thread>
#include <utility>

namespace statecradle {

TickScheduler::TickScheduler(double tick_rate_hz, StepFn on_step)
    : fixed_dt_(1.0 / tick_rate_hz), on_step_(std::move(on_step)) {}

void TickScheduler::step_once() {
    TickContext ctx{tick_count_, fixed_dt_,
                      static_cast<double>(tick_count_) * fixed_dt_};
    on_step_(ctx);
    ++tick_count_;
}

void TickScheduler::run(const std::function<bool()>& should_stop) {
    auto previous = Clock::now();

    while (!should_stop()) {
        const auto current = Clock::now();
        double frame_time = Duration(current - previous).count();
        previous = current;

        frame_time = std::min(frame_time, kMaxFrameTime);
        accumulator_ += frame_time;

        while (accumulator_ >= fixed_dt_) {
            step_once();
            accumulator_ -= fixed_dt_;
        }

        // Sleep off whatever time remains before the next fixed step is
        // due, instead of busy-spinning the core. This is a *server*, and
        // it likely shares hardware with other shards -- burning a full
        // core per shard just to poll a clock does not scale.
        const auto next_tick_in = Duration(fixed_dt_ - accumulator_);
        if (next_tick_in.count() > 0.0) {
            std::this_thread::sleep_for(
                std::chrono::duration_cast<std::chrono::microseconds>(
                    next_tick_in));
        }
    }
}

} // namespace statecradle
