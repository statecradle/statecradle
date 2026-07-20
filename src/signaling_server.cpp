#include "statecradle/signaling_server.hpp"

#include <nlohmann/json.hpp>

#include <optional>
#include <variant>

namespace statecradle {

using json = nlohmann::json;

namespace {

rtc::WebSocketServer::Configuration make_ws_config(std::uint16_t port,
                                                    const std::string& bind_address) {
    rtc::WebSocketServer::Configuration cfg;
    cfg.port = port;
    // Bind explicitly rather than leaving it unset -- some hosts (minimal
    // containers among them) have no IPv6 stack at all, and an unqualified
    // bind can try IPv6 first and fail outright. A normal desktop Linux box
    // has both stacks and "0.0.0.0" works fine there.
    cfg.bindAddress = bind_address;
    return cfg;
}

} // namespace

SignalingServer::SignalingServer(RtcTransport& transport, std::uint16_t port,
                                  std::string bind_address)
    : transport_(transport), ws_server_(make_ws_config(port, bind_address)) {
    // One callback for the whole transport, not per-connection: whenever
    // RtcTransport produces an answer or a trickled candidate for some
    // session, look up which WebSocket that session belongs to and forward
    // it as a JSON frame.
    transport_.set_signaling_out([this](SessionId id, SignalingMessage msg) {
        std::shared_ptr<rtc::WebSocket> ws;
        {
            std::lock_guard<std::mutex> lock(connections_mutex_);
            auto it = connections_.find(id);
            if (it == connections_.end()) return;
            ws = it->second;
        }
        if (!ws || !ws->isOpen()) return;

        json j;
        if (msg.kind == SignalingMessage::Kind::Description) {
            j["type"] = msg.sdp_type; // "answer" in practice -- we're always the answerer
            j["sdp"] = msg.payload;
        } else {
            j["type"] = "candidate";
            j["candidate"] = msg.payload;
            j["mid"] = msg.mid;
        }
        ws->send(j.dump());
    });

    ws_server_.onClient([this](std::shared_ptr<rtc::WebSocket> ws) {
        handle_client(std::move(ws));
    });
}

std::uint16_t SignalingServer::port() const { return ws_server_.port(); }

void SignalingServer::handle_client(std::shared_ptr<rtc::WebSocket> ws) {
    // Lives as long as this connection's callbacks might fire, which is why
    // it's a shared_ptr rather than a plain local -- the lambdas below
    // outlive this function call.
    auto session_id = std::make_shared<std::optional<SessionId>>();

    ws->onMessage([this, ws, session_id](rtc::message_variant data) {
        if (!std::holds_alternative<std::string>(data)) return; // ignore binary frames

        json parsed;
        try {
            parsed = json::parse(std::get<std::string>(data));
        } catch (const json::parse_error&) {
            return; // malformed frame -- a production build would log and
                    // likely close the connection; skipped here for brevity
        }

        const std::string type = parsed.value("type", "");

        if (type == "offer") {
            if (*session_id) return; // one offer per connection; ignore repeats
            const SessionId id = transport_.create_session();
            *session_id = id;
            {
                std::lock_guard<std::mutex> lock(connections_mutex_);
                connections_[id] = ws;
            }
            transport_.set_remote_description(id, "offer", parsed.value("sdp", ""));
        } else if (type == "candidate" && *session_id) {
            transport_.add_remote_candidate(**session_id, parsed.value("candidate", ""),
                                             parsed.value("mid", ""));
        }
    });

    ws->onClosed([this, session_id]() {
        if (!*session_id) return;
        transport_.close(**session_id);
        std::lock_guard<std::mutex> lock(connections_mutex_);
        connections_.erase(**session_id);
    });
}

} // namespace statecradle