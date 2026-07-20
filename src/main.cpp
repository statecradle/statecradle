#include "statecradle/rtc_transport.hpp"
#include "statecradle/signaling_server.hpp"
#include "statecradle/tick_scheduler.hpp"

#include <rtc/rtc.hpp>

#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace {

std::sig_atomic_t g_should_stop = 0;
void handle_signal(int) { g_should_stop = 1; }

std::uint16_t signaling_port_from_env() {
    if (const char* env = std::getenv("STATECRADLE_PORT")) {
        return static_cast<std::uint16_t>(std::atoi(env));
    }
    return 8080;
}

std::string bind_address_from_env() {
    if (const char* env = std::getenv("STATECRADLE_BIND_ADDRESS")) {
        return env;
    }
    return "0.0.0.0"; // all interfaces -- override for local-only testing
                       // on a host where this somehow doesn't work
}

} // namespace

int main() {
    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);

    rtc::InitLogger(rtc::LogLevel::Warning);

    constexpr double kTickRateHz = 60.0;
    const std::uint16_t port = signaling_port_from_env();
    const std::string bind_address = bind_address_from_env();

    statecradle::RtcTransport transport;
    statecradle::SignalingServer signaling(transport, port, bind_address);

    std::printf("statecradle listening for signaling on ws://%s:%u\n",
                bind_address.c_str(), signaling.port());
    std::printf("tick rate: %.0f Hz\n", kTickRateHz);

    statecradle::TickScheduler scheduler(
        kTickRateHz, [&](const statecradle::TickContext& ctx) {
            // Placeholder world step: log transport events for now. The
            // entity/world state model that actually reacts to these
            // (movement deltas, actions, etc.) is the next piece to land --
            // this callback is the seam it plugs into.
            for (auto& ev : transport.drain_events()) {
                switch (ev.type) {
                case statecradle::TransportEventType::Connected:
                    std::printf("[tick %llu] session %llu connected\n",
                                static_cast<unsigned long long>(ctx.tick_index),
                                static_cast<unsigned long long>(ev.session_id));
                    break;
                case statecradle::TransportEventType::Disconnected:
                    std::printf("[tick %llu] session %llu disconnected\n",
                                static_cast<unsigned long long>(ctx.tick_index),
                                static_cast<unsigned long long>(ev.session_id));
                    break;
                case statecradle::TransportEventType::Message:
                    std::printf("[tick %llu] session %llu sent: %s\n",
                                static_cast<unsigned long long>(ctx.tick_index),
                                static_cast<unsigned long long>(ev.session_id),
                                ev.data.c_str());
                    break;
                }
            }
        });

    scheduler.run([]() { return g_should_stop != 0; });

    std::printf("shutting down after %llu ticks\n",
                static_cast<unsigned long long>(scheduler.tick_count()));
    return 0;
}