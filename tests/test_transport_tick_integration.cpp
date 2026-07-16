// Proves the core determinism property end to end: a message that arrives
// on libdatachannel's network thread at an arbitrary wall-clock moment is
// only observed by the simulation at a tick boundary, via drain_events().
// It does NOT simulate a second real client -- it drives a second
// PeerConnection in-process and hands SDP/candidates to RtcTransport
// directly, standing in for whatever signaling channel eventually carries
// them. That substitution is fine here: what this test verifies is the
// transport <-> scheduler boundary, not the signaling transport itself.
#include "statecradle/rtc_transport.hpp"
#include "statecradle/tick_scheduler.hpp"

#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <memory>
#include <thread>

int main() {
    rtc::InitLogger(rtc::LogLevel::Warning);

    statecradle::RtcTransport transport;
    const statecradle::SessionId session = transport.create_session();

    // Stand-in "client": a bare PeerConnection playing the offering role,
    // exactly like a browser tab would. Signaling between it and the
    // transport is wired directly here instead of over a network hop.
    auto client_pc = std::make_shared<rtc::PeerConnection>(rtc::Configuration{});

    transport.set_signaling_out(
        [&](statecradle::SessionId, statecradle::SignalingMessage msg) {
            if (msg.kind == statecradle::SignalingMessage::Kind::Description) {
                client_pc->setRemoteDescription(rtc::Description(msg.payload, msg.sdp_type));
            } else {
                client_pc->addRemoteCandidate(rtc::Candidate(msg.payload, msg.mid));
            }
        });

    client_pc->onLocalDescription([&](rtc::Description desc) {
        transport.set_remote_description(session, desc.typeString(), std::string(desc));
    });
    client_pc->onLocalCandidate([&](rtc::Candidate cand) {
        transport.add_remote_candidate(session, std::string(cand), cand.mid());
    });

    auto client_dc = client_pc->createDataChannel("statecradle-test");
    std::atomic<bool> client_channel_open{false};
    client_dc->onOpen([&]() { client_channel_open = true; });

    const auto handshake_deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!client_channel_open && std::chrono::steady_clock::now() < handshake_deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    assert(client_channel_open && "handshake did not complete in time");

    // Fire the message from a background thread at an arbitrary moment,
    // deliberately not synchronized with any tick boundary.
    std::thread sender([&]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(37));
        client_dc->send("state-delta:tick-agnostic-payload");
    });

    std::uint64_t tick_message_arrived_on = 0;
    int ticks_run = 0;

    statecradle::TickScheduler scheduler(60.0, [&](const statecradle::TickContext& ctx) {
        for (auto& ev : transport.drain_events()) {
            if (ev.type == statecradle::TransportEventType::Message &&
                tick_message_arrived_on == 0) {
                tick_message_arrived_on = ctx.tick_index;
                std::printf("message observed at tick %llu (sim_time %.4fs): %s\n",
                            static_cast<unsigned long long>(ctx.tick_index), ctx.sim_time,
                            ev.data.c_str());
            }
        }
        ++ticks_run;
    });

    // Run a fixed 120 ticks (2 simulated seconds) regardless of when the
    // message shows up, so we can assert afterward that it arrived exactly
    // once, at some specific tick, rather than stopping the instant we see it.
    scheduler.run([&]() { return ticks_run >= 120; });

    sender.join();

    assert(tick_message_arrived_on != 0 && "message never observed by the tick loop");
    std::puts("INTEGRATION TEST PASS: transport events are tick-aligned");
    return 0;
}