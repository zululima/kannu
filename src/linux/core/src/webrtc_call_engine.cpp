#include "kannu/webrtc_call_engine.h"

#include "kannu_webrtc.h"
#include "kannu/listeners.h"

namespace kannu {

// Who hears of a link's changes. libkannu_webrtc calls in on a thread of WebRTC's own.
struct WebRTCCallEngine::Listeners : kannu::Listeners<CallLinkUpdate> {
    static void onLink(void* context, const char* link, KannuCallLinkState state) {
        CallLinkUpdate update{link, CallLinkState::connecting};
        if (state == KANNU_CALL_LINK_CONNECTED) update.state = CallLinkState::connected;
        if (state == KANNU_CALL_LINK_FAILED) update.state = CallLinkState::failed;
        static_cast<Listeners*>(context)->deliver(update);
    }
};

struct WebRTCCallEngine::Handle {
    KannuCallEngine* engine = nullptr;

    ~Handle() { kannu_call_engine_free(engine); }
};

namespace {

// Takes ownership of a string the engine handed out.
std::string taken(char* text) {
    std::string out = text ? text : "";
    kannu_call_string_free(text);
    return out;
}

void check(KannuCallStatus status, char* error) {
    std::string detail = taken(error);
    switch (status) {
    case KANNU_CALL_OK:
        return;
    case KANNU_CALL_NO_MICROPHONE:
        throw Error(Error::Code::microphoneUnavailable, detail);
    case KANNU_CALL_NOT_STARTED:
        throw Error(Error::Code::other, "the call engine is not started");
    case KANNU_CALL_NO_SUCH_LINK:
        throw Error(Error::Code::other, "no such link");
    case KANNU_CALL_FAILED:
        break;
    }
    throw Error(Error::Code::other, detail.empty() ? "WebRTC failed" : detail);
}

}  // namespace

WebRTCCallEngine::WebRTCCallEngine(Options options)
    : listeners_(std::make_shared<Listeners>()), handle_(std::make_unique<Handle>()) {
    std::vector<const char*> stun;
    for (const auto& server : options.stunServers) stun.push_back(server.c_str());
    KannuCallOptions made{};
    made.audio = options.audio == Options::Audio::silent ? KANNU_CALL_AUDIO_SILENT
                                                         : KANNU_CALL_AUDIO_DEVICES;
    made.loopback_only = options.loopbackOnly ? 1 : 0;
    made.stun_servers = stun.data();
    made.stun_server_count = stun.size();
    made.gathering_timeout_ms = static_cast<std::uint32_t>(options.gatheringTimeout.count());
    handle_->engine = kannu_call_engine_new(&made, &Listeners::onLink, listeners_.get());
    if (!handle_->engine) throw Error(Error::Code::other, "WebRTC's threads did not start");
}

WebRTCCallEngine::WebRTCCallEngine() : WebRTCCallEngine(Options()) {}

WebRTCCallEngine::~WebRTCCallEngine() = default;

void WebRTCCallEngine::start() {
    char* error = nullptr;
    check(kannu_call_engine_start(handle_->engine, &error), error);
}

void WebRTCCallEngine::stop() {
    kannu_call_engine_stop(handle_->engine);
    std::lock_guard lock(mutex_);
    open_.clear();
}

void WebRTCCallEngine::setMuted(bool muted) {
    kannu_call_engine_set_muted(handle_->engine, muted ? 1 : 0);
}

std::string WebRTCCallEngine::offer(const std::string& link) {
    char* sdp = nullptr;
    char* error = nullptr;
    check(kannu_call_engine_offer(handle_->engine, link.c_str(), &sdp, &error), error);
    std::lock_guard lock(mutex_);
    open_.insert(link);
    return taken(sdp);
}

std::string WebRTCCallEngine::answer(const std::string& link, const std::string& offer) {
    char* sdp = nullptr;
    char* error = nullptr;
    check(kannu_call_engine_answer(handle_->engine, link.c_str(), offer.c_str(), &sdp, &error),
          error);
    std::lock_guard lock(mutex_);
    open_.insert(link);
    return taken(sdp);
}

void WebRTCCallEngine::accept(const std::string& answer, const std::string& link) {
    char* error = nullptr;
    check(kannu_call_engine_accept(handle_->engine, link.c_str(), answer.c_str(), &error), error);
}

void WebRTCCallEngine::close(const std::string& link) {
    kannu_call_engine_close(handle_->engine, link.c_str());
    std::lock_guard lock(mutex_);
    open_.erase(link);
}

std::unique_ptr<Subscription> WebRTCCallEngine::updates(
    std::function<void(const CallLinkUpdate&)> onUpdate) {
    return listeners_->add(std::move(onUpdate));
}

std::optional<WebRTCCallEngine::AudioCounters> WebRTCCallEngine::audioCounters(
    const std::string& link) {
    AudioCounters counters;
    if (kannu_call_engine_audio_counters(handle_->engine, link.c_str(), &counters.packetsSent,
                                         &counters.packetsReceived) != KANNU_CALL_OK)
        return std::nullopt;
    return counters;
}

std::vector<std::string> WebRTCCallEngine::openLinks() {
    std::lock_guard lock(mutex_);
    return {open_.begin(), open_.end()};
}

}  // namespace kannu
