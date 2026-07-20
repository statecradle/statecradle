#pragma once

#include "statecradle/rtc_transport.hpp"

#include <rtc/rtc.hpp>

#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace statecradle {

// A minimal WebSocket signaling server: a client connects, sends a JSON
// offer, gets a JSON answer back, and both sides trickle ICE candidates
// the same way. Its only job is getting an SDP offer from a real remote
// client (a browser tab, or another libdatachannel process) into
// RtcTransport, and carrying the answer/candidates back out. It holds no
// simulation state and makes no gameplay decisions -- swap it for a
// different signaling transport (an HTTP long-poll endpoint behind a load
// balancer, say) and RtcTransport does not change at all.
//
// Wire protocol, one JSON object per WebSocket text frame:
//   client -> server  {"type":"offer","sdp":"..."}
//   client -> server  {"type":"candidate","candidate":"...","mid":"..."}
//   server -> client  {"type":"answer","sdp":"..."}
//   server -> client  {"type":"candidate","candidate":"...","mid":"..."}
//
// One WebSocket connection maps to exactly one session/PeerConnection,
// created on that connection's first "offer" message.
class SignalingServer {
public:
    // bind_address defaults to all interfaces, which is what a real
    // deployment accepting connections from actual remote clients needs.
    // Override it (to "127.0.0.1", say) only for local-only testing on a
    // host where binding to 0.0.0.0 is somehow unavailable.
    SignalingServer(RtcTransport& transport, std::uint16_t port,
                     std::string bind_address = "0.0.0.0");

    std::uint16_t port() const;

private:
    void handle_client(std::shared_ptr<rtc::WebSocket> ws);

    RtcTransport& transport_;
    rtc::WebSocketServer ws_server_;

    std::mutex connections_mutex_;
    std::unordered_map<SessionId, std::shared_ptr<rtc::WebSocket>> connections_;
};

} // namespace statecradle