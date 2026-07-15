#include "statecradle/tick_scheduler.hpp"

#include <csignal>
#include <cstdint>
#include <cstdio>

namespace {

std::sig_atomic_t g_should_stop = 0;

void handle_sigint(int) { g_should_stop = 1; }

} // namespace

int main(int argc, char** argv) {
    std::signal(SIGINT, handle_sigint);
    std::signal(SIGTERM, handle_sigint);

    constexpr double kTickRateHz = 60.0;
    constexpr auto kTickRateInt = static_cast<std::uint64_t>(kTickRateHz);

    // Demo run length: stop automatically after 3 simulated seconds, unless
    // interrupted first. Real deployments run until SIGTERM/SIGINT.
    constexpr double kDemoDurationSec = 3.0;
    constexpr std::uint64_t kDemoTickLimit =
        static_cast<std::uint64_t>(kDemoDurationSec * kTickRateHz);

    std::puts("statecradle -- tick scheduler smoke test");
    std::printf("tick rate: %.0f Hz | fixed dt: %.6f s\n", kTickRateHz,
                1.0 / kTickRateHz);

    statecradle::TickScheduler scheduler(
        kTickRateHz, [](const statecradle::TickContext& ctx) {
            // Placeholder world step. Real entity/physics updates plug in
            // here in the next pass -- this callback is the seam where the
            // simulation layer attaches to the scheduler.
            if (ctx.tick_index % kTickRateInt == 0) {
                std::printf("tick %6llu | sim_time %.3fs\n",
                            static_cast<unsigned long long>(ctx.tick_index),
                            ctx.sim_time);
            }
        });

    scheduler.run([&]() {
        return g_should_stop != 0 || scheduler.tick_count() >= kDemoTickLimit;
    });

    std::printf("stopped after %llu ticks (%.3f simulated seconds)\n",
                static_cast<unsigned long long>(scheduler.tick_count()),
                static_cast<double>(scheduler.tick_count()) / kTickRateHz);

    return 0;
}
