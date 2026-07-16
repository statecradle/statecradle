#pragma once

#include <rtc/rtc.hpp>

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace statecradle {

using SessionId = std::uint64_t;

enum class TransportEventType { Connected, Disconnected, Message };

struct TransportEvent {
    SessionId session_id;
    TransportEventType type;
    std::string data; // populated for Message events, empty otherwise
};

// A signaling message the transport needs delivered to the remote peer --
// an SDP description or an ICE candidate. This class deliberately does not
// know how signaling messages actually reach the client (WebSocket, HTTP
// long-poll, whatever) -- it just hands them to whatever callback the
// signaling layer registers. That layer is a separate component; keeping
// the transport ignorant of it means we can swap signaling mechanisms
// without touching this class.
struct SignalingMessage {
    enum class Kind { Description, Candidate } kind;
    std::string sdp_type;    // "offer" / "answer", only set for Kind::Description
    std::string payload;     // SDP text, or candidate string
    std::string mid;         // media/data stream identifier, only set for Kind::Candidate
};

// Wraps one WebRTC PeerConnection per connected client. All network
// callbacks from libdatachannel fire on its internal thread pool, not on
// the simulation thread -- if the sim read connection state or messages
// directly from those callbacks, two runs of "the same" match could
// process a given message on different ticks depending on OS scheduling,
// which breaks the determinism guarantee the tick scheduler exists to
// provide. So nothing here touches simulation state. Every callback does
// exactly one thing: push a TransportEvent onto a mutex-guarded queue.
// The simulation thread drains that queue exactly once per fixed tick,
// via drain_events(), so from the sim's point of view network events
// arrive in discrete, tick-aligned batches instead of trickling in
// whenever the OS feels like scheduling a callback.
class RtcTransport {
public:
    using SignalingOutFn = std::function<void(SessionId, SignalingMessage)>;

    explicit RtcTransport(rtc::Configuration config = {});

    // Called by the signaling layer once it has an offer from a new client.
    // Allocates a PeerConnection, wires its callbacks, and returns the
    // session id the caller should track. This does NOT block on the
    // handshake completing -- Connected/Disconnected arrive later as
    // ordinary events out of drain_events().
    SessionId create_session();

    void set_signaling_out(SignalingOutFn fn) { signaling_out_ = std::move(fn); }

    void set_remote_description(SessionId id, const std::string& sdp_type,
                                 const std::string& sdp);
    void add_remote_candidate(SessionId id, const std::string& candidate,
                               const std::string& mid);

    void send(SessionId id, std::string_view data);
    void close(SessionId id);

    // Thread-safe. Call exactly once per tick from the simulation thread.
    std::vector<TransportEvent> drain_events();

private:
    void push_event(TransportEvent ev);

    rtc::Configuration config_;
    SignalingOutFn signaling_out_;

    std::mutex sessions_mutex_;
    std::unordered_map<SessionId, std::shared_ptr<rtc::PeerConnection>> peer_connections_;
    std::unordered_map<SessionId, std::shared_ptr<rtc::DataChannel>> data_channels_;
    SessionId next_session_id_ = 1;

    std::mutex queue_mutex_;
    std::deque<TransportEvent> event_queue_;
};

} // namespace statecradle