#include "statecradle/rtc_transport.hpp"
#include "statecradle/signaling_server.hpp"
#include "statecradle/tick_scheduler.hpp"
#include "statecradle/world.hpp"

#include <rtc/rtc.hpp>

#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <nlohmann/json.hpp>
#include <unordered_map>

using json = nlohmann::json;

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
    return "0.0.0.0";
}

std::string serialize_state(std::uint64_t tick, const statecradle::World& world) {
    json state;
    state["type"] = "state";
    state["tick"] = tick;
    auto entities = json::array();
    for (const auto& [id, e] : world.entities()) {
        entities.push_back({{"id", id}, {"x", e.x}, {"y", e.y}});
    }
    state["entities"] = std::move(entities);
    return state.dump();
}

} // namespace

int main() {
    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);

    rtc::InitLogger(rtc::LogLevel::Warning);

    constexpr double kTickRateHz = 60.0;
    // Broadcasting every tick wastes bandwidth for no gain most players
    // would notice -- 20 Hz state updates over a 60 Hz sim is a common
    // MMO split (simulate precisely, network coarsely). The two rates are
    // deliberately decoupled here rather than hard-wired equal.
    constexpr double kBroadcastRateHz = 20.0;
    constexpr auto kTicksPerBroadcast =
        static_cast<std::uint64_t>(kTickRateHz / kBroadcastRateHz);

    const std::uint16_t port = signaling_port_from_env();
    const std::string bind_address = bind_address_from_env();

    statecradle::RtcTransport transport;
    statecradle::SignalingServer signaling(transport, port, bind_address);
    statecradle::World world;
    std::unordered_map<statecradle::SessionId, statecradle::EntityId> session_entities;

    std::printf("statecradle listening for signaling on ws://%s:%u\n",
                bind_address.c_str(), signaling.port());
    std::printf("sim rate: %.0f Hz | broadcast rate: %.0f Hz\n", kTickRateHz,
                kBroadcastRateHz);

    statecradle::TickScheduler scheduler(
        kTickRateHz, [&](const statecradle::TickContext& ctx) {
            // 1. Drain transport events and turn them into world mutations.
            //    This is the only place network state touches sim state,
            //    and it happens at a fixed point in the tick -- not
            //    whenever the network happened to receive something.
            for (auto& ev : transport.drain_events()) {
                switch (ev.type) {
                case statecradle::TransportEventType::Connected: {
                    const auto entity_id = world.spawn_entity();
                    session_entities[ev.session_id] = entity_id;
                    std::printf("[tick %llu] session %llu connected -> entity %llu\n",
                                static_cast<unsigned long long>(ctx.tick_index),
                                static_cast<unsigned long long>(ev.session_id),
                                static_cast<unsigned long long>(entity_id));
                    break;
                }
                case statecradle::TransportEventType::Disconnected: {
                    if (auto it = session_entities.find(ev.session_id);
                        it != session_entities.end()) {
                        world.despawn_entity(it->second);
                        session_entities.erase(it);
                    }
                    std::printf("[tick %llu] session %llu disconnected\n",
                                static_cast<unsigned long long>(ctx.tick_index),
                                static_cast<unsigned long long>(ev.session_id));
                    break;
                }
                case statecradle::TransportEventType::Message: {
                    auto it = session_entities.find(ev.session_id);
                    if (it == session_entities.end()) break;
                    try {
                        json msg = json::parse(ev.data);
                        if (msg.value("type", "") == "input") {
                            world.set_input(it->second, msg.value("dx", 0.0),
                                             msg.value("dy", 0.0));
                        }
                    } catch (const json::parse_error&) {
                        // malformed input frame -- ignored, not fatal
                    }
                    break;
                }
                }
            }

            // 2. Advance the simulation exactly one fixed step.
            world.step(ctx.fixed_dt);

            // 3. Broadcast state at the decoupled network rate.
            if (ctx.tick_index % kTicksPerBroadcast == 0) {
                const std::string payload = serialize_state(ctx.tick_index, world);
                for (const auto& [session_id, entity_id] : session_entities) {
                    (void)entity_id;
                    transport.send(session_id, payload);
                }
            }
        });

    scheduler.run([]() { return g_should_stop != 0; });

    std::printf("shutting down after %llu ticks\n",
                static_cast<unsigned long long>(scheduler.tick_count()));
    return 0;
}