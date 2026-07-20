// Not part of the shipped server -- a small standalone tool that plays the
// client role for manual testing: connect to a running statecradle_server
// over a real WebSocket (a separate OS process, real loopback TCP, not an
// in-process stand-in like the unit tests use), negotiate a real WebRTC
// data channel, and send one message. Useful for confirming the signaling
// server works against something that isn't itself before wiring up an
// actual browser client.
#include <rtc/rtc.hpp>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <thread>

using json = nlohmann::json;

int main(int argc, char** argv) {
    rtc::InitLogger(rtc::LogLevel::Warning);

    const std::string host = argc > 1 ? argv[1] : "127.0.0.1";
    const std::string port = argc > 2 ? argv[2] : "8080";
    const std::string url = "ws://" + host + ":" + port;

    auto signaling = std::make_shared<rtc::WebSocket>();
    auto pc = std::make_shared<rtc::PeerConnection>(rtc::Configuration{});

    std::atomic<bool> signaling_open{false};
    std::atomic<bool> channel_open{false};
    std::atomic<bool> message_sent{false};

    signaling->onOpen([&]() {
        std::printf("signaling connected to %s\n", url.c_str());
        signaling_open = true;
    });
    signaling->onError([&](std::string err) {
        std::fprintf(stderr, "signaling error: %s\n", err.c_str());
    });

    // Forward whatever the server sends back (answer, trickled candidates)
    // into the local PeerConnection -- the client-side mirror of what
    // SignalingServer does on the server side.
    signaling->onMessage([&](rtc::message_variant data) {
        if (!std::holds_alternative<std::string>(data)) return;
        json parsed = json::parse(std::get<std::string>(data));
        const std::string type = parsed.value("type", "");
        if (type == "answer") {
            pc->setRemoteDescription(rtc::Description(parsed.value("sdp", ""), type));
        } else if (type == "candidate") {
            pc->addRemoteCandidate(
                rtc::Candidate(parsed.value("candidate", ""), parsed.value("mid", "")));
        }
    });

    pc->onLocalDescription([&](rtc::Description desc) {
        json j;
        j["type"] = desc.typeString(); // "offer"
        j["sdp"] = std::string(desc);
        signaling->send(j.dump());
    });
    pc->onLocalCandidate([&](rtc::Candidate cand) {
        json j;
        j["type"] = "candidate";
        j["candidate"] = std::string(cand);
        j["mid"] = cand.mid();
        signaling->send(j.dump());
    });

    signaling->open(url);

    const auto signaling_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!signaling_open && std::chrono::steady_clock::now() < signaling_deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    if (!signaling_open) {
        std::fprintf(stderr, "signaling never connected -- is the server running on %s?\n",
                     url.c_str());
        return 1;
    }

    // Only now create the data channel -- this is what triggers offer
    // generation, and the offer has to have somewhere to go.
    auto dc = pc->createDataChannel("statecradle-dev-client");
    dc->onOpen([&]() {
        channel_open = true;
        std::puts("data channel open, sending test message");
        dc->send("hello from real client process");
        message_sent = true;
    });

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (std::chrono::steady_clock::now() < deadline) {
        if (message_sent) {
            std::puts("done -- check the server's log for the received message");
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            return 0;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    std::fprintf(stderr,
                 "timed out (signaling_open=%d channel_open=%d) -- is the server running?\n",
                 signaling_open.load(), channel_open.load());
    return 1;
}