#include "statecradle/rtc_transport.hpp"

#include <atomic>
#include <utility>

namespace statecradle {

RtcTransport::RtcTransport(rtc::Configuration config) : config_(std::move(config)) {}

SessionId RtcTransport::create_session() {
    std::lock_guard<std::mutex> lock(sessions_mutex_);

    const SessionId id = next_session_id_++;
    auto pc = std::make_shared<rtc::PeerConnection>(config_);

    pc->onLocalDescription([this, id](rtc::Description desc) {
        if (!signaling_out_) return;
        SignalingMessage msg;
        msg.kind = SignalingMessage::Kind::Description;
        msg.sdp_type = desc.typeString();
        msg.payload = std::string(desc);
        signaling_out_(id, std::move(msg));
    });

    pc->onLocalCandidate([this, id](rtc::Candidate cand) {
        if (!signaling_out_) return;
        SignalingMessage msg;
        msg.kind = SignalingMessage::Kind::Candidate;
        msg.payload = std::string(cand);
        msg.mid = cand.mid();
        signaling_out_(id, std::move(msg));
    });

    // A teardown can transition through more than one of Disconnected /
    // Failed / Closed on its way down; without a guard we'd emit a
    // Disconnected event once per state transition instead of once per
    // session, which is exactly the duplicate-event bug testing caught.
    auto disconnected_sent = std::make_shared<std::atomic<bool>>(false);

    pc->onStateChange([this, id, disconnected_sent](rtc::PeerConnection::State state) {
        if (state == rtc::PeerConnection::State::Connected) {
            push_event({id, TransportEventType::Connected, {}});
        } else if (state == rtc::PeerConnection::State::Disconnected ||
                   state == rtc::PeerConnection::State::Failed ||
                   state == rtc::PeerConnection::State::Closed) {
            if (!disconnected_sent->exchange(true)) {
                push_event({id, TransportEventType::Disconnected, {}});
            }
        }
    });

    // The client is the offering side and creates the data channel; the
    // server (this side) is the answerer and receives it here. One
    // session currently maps to one data channel -- multiplexing several
    // logical channels (movement vs. chat vs. inventory, say) over one
    // PeerConnection is a later refinement, not a change to this shape.
    pc->onDataChannel([this, id](std::shared_ptr<rtc::DataChannel> dc) {
        dc->onMessage([this, id](rtc::message_variant msg) {
            if (std::holds_alternative<std::string>(msg)) {
                push_event({id, TransportEventType::Message, std::get<std::string>(msg)});
            }
        });

        std::lock_guard<std::mutex> lock(sessions_mutex_);
        data_channels_[id] = std::move(dc);
    });

    peer_connections_[id] = std::move(pc);
    return id;
}

void RtcTransport::set_remote_description(SessionId id, const std::string& sdp_type,
                                           const std::string& sdp) {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    auto it = peer_connections_.find(id);
    if (it == peer_connections_.end()) return;
    it->second->setRemoteDescription(rtc::Description(sdp, sdp_type));
}

void RtcTransport::add_remote_candidate(SessionId id, const std::string& candidate,
                                         const std::string& mid) {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    auto it = peer_connections_.find(id);
    if (it == peer_connections_.end()) return;
    it->second->addRemoteCandidate(rtc::Candidate(candidate, mid));
}

void RtcTransport::send(SessionId id, std::string_view data) {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    auto it = data_channels_.find(id);
    if (it == data_channels_.end() || !it->second->isOpen()) return;
    it->second->send(std::string(data));
}

void RtcTransport::close(SessionId id) {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    if (auto it = data_channels_.find(id); it != data_channels_.end()) {
        it->second->close();
        data_channels_.erase(it);
    }
    if (auto it = peer_connections_.find(id); it != peer_connections_.end()) {
        it->second->close();
        peer_connections_.erase(it);
    }
}

std::vector<TransportEvent> RtcTransport::drain_events() {
    std::deque<TransportEvent> local;
    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        std::swap(local, event_queue_);
    }
    return std::vector<TransportEvent>(local.begin(), local.end());
}

void RtcTransport::push_event(TransportEvent ev) {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    event_queue_.push_back(std::move(ev));
}

} // namespace statecradle