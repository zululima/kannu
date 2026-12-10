// The call engine on WebRTC behind kannu_webrtc.h, the one file of the app that uses WebRTC's
// API, as WebRTCCallEngine.swift is on the Mac. It mirrors that file for sound and for the video
// section every description carries; sharing this device's screen and drawing another's are
// not built.

#include "kannu_webrtc.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "api/audio/audio_device.h"
#include "api/audio/builtin_audio_processing_builder.h"
#include "api/audio/create_audio_device_module.h"
#include "api/audio_codecs/builtin_audio_decoder_factory.h"
#include "api/audio_codecs/builtin_audio_encoder_factory.h"
#include "api/create_peerconnection_factory.h"
#include "api/environment/environment_factory.h"
#include "api/jsep.h"
#include "api/peer_connection_interface.h"
#include "api/set_local_description_observer_interface.h"
#include "api/set_remote_description_observer_interface.h"
#include "api/stats/rtc_stats_collector_callback.h"
#include "api/stats/rtcstats_objects.h"
#include "api/video_codecs/video_decoder_factory_template.h"
#include "api/video_codecs/video_decoder_factory_template_libvpx_vp8_adapter.h"
#include "api/video_codecs/video_decoder_factory_template_open_h264_adapter.h"
#include "api/video_codecs/video_encoder_factory_template.h"
#include "api/video_codecs/video_encoder_factory_template_libvpx_vp8_adapter.h"
#include "api/video_codecs/video_encoder_factory_template_open_h264_adapter.h"
#include "rtc_base/network_constants.h"
#include "rtc_base/ssl_adapter.h"
#include "rtc_base/thread.h"
#include "silent_audio_device.h"

#define KANNU_EXPORT extern "C" __attribute__((visibility("default")))

namespace {

using std::chrono::milliseconds;

// How long a step of WebRTC's own, such as making a description, may take before the engine
// gives up on it.
constexpr milliseconds stepTimeout(10000);

char* copied(const std::string& text) {
    char* out = static_cast<char*>(std::malloc(text.size() + 1));
    if (out) std::memcpy(out, text.c_str(), text.size() + 1);
    return out;
}

KannuCallStatus failed(char** error, const std::string& text,
                       KannuCallStatus status = KANNU_CALL_FAILED) {
    if (error) *error = copied(text);
    return status;
}

// One value that a WebRTC thread delivers and a caller waits for.
template <typename Value>
class Pending {
public:
    void set(Value value) {
        std::lock_guard lock(mutex_);
        if (value_) return;
        value_ = std::move(value);
        ready_.notify_all();
    }

    std::optional<Value> wait(milliseconds timeout) {
        std::unique_lock lock(mutex_);
        ready_.wait_for(lock, timeout, [this] { return value_.has_value(); });
        return std::move(value_);
    }

private:
    std::mutex mutex_;
    std::condition_variable ready_;
    std::optional<Value> value_;
};

struct Made {
    std::unique_ptr<webrtc::SessionDescriptionInterface> description;
    std::string error;
};

class MakeObserver : public webrtc::CreateSessionDescriptionObserver {
public:
    void OnSuccess(webrtc::SessionDescriptionInterface* description) override {
        result.set(Made{std::unique_ptr<webrtc::SessionDescriptionInterface>(description), {}});
    }
    void OnFailure(webrtc::RTCError error) override {
        result.set(Made{nullptr, error.message()});
    }

    Pending<Made> result;
};

class SetLocalObserver : public webrtc::SetLocalDescriptionObserverInterface {
public:
    void OnSetLocalDescriptionComplete(webrtc::RTCError error) override {
        result.set(error.ok() ? std::string() : std::string(error.message()));
    }

    Pending<std::string> result;
};

class SetRemoteObserver : public webrtc::SetRemoteDescriptionObserverInterface {
public:
    void OnSetRemoteDescriptionComplete(webrtc::RTCError error) override {
        result.set(error.ok() ? std::string() : std::string(error.message()));
    }

    Pending<std::string> result;
};

struct Counters {
    uint64_t sent = 0;
    uint64_t received = 0;
};

class StatsObserver : public webrtc::RTCStatsCollectorCallback {
public:
    void OnStatsDelivered(const webrtc::scoped_refptr<const webrtc::RTCStatsReport>& report) override {
        Counters counters;
        for (const auto* stream : report->GetStatsOfType<webrtc::RTCOutboundRtpStreamStats>())
            if (stream->kind == "audio") counters.sent += stream->packets_sent.value_or(0);
        for (const auto* stream : report->GetStatsOfType<webrtc::RTCInboundRtpStreamStats>())
            if (stream->kind == "audio") counters.received += stream->packets_received.value_or(0);
        result.set(counters);
    }

    Pending<Counters> result;
};

// Opens once; everyone waiting, before or after, goes on.
class Gate {
public:
    void open() {
        std::lock_guard lock(mutex_);
        open_ = true;
        opened_.notify_all();
    }

    void wait(milliseconds timeout) {
        std::unique_lock lock(mutex_);
        opened_.wait_for(lock, timeout, [this] { return open_; });
    }

private:
    std::mutex mutex_;
    std::condition_variable opened_;
    bool open_ = false;
};

// WebRTC calls it on its signaling thread; it hands on the two changes the engine needs.
class LinkObserver final : public webrtc::PeerConnectionObserver {
public:
    LinkObserver(std::string link, KannuCallLinkCallback onLink, void* context)
        : link_(std::move(link)), onLink_(onLink), context_(context) {}

    void OnSignalingChange(webrtc::PeerConnectionInterface::SignalingState) override {}
    void OnDataChannel(webrtc::scoped_refptr<webrtc::DataChannelInterface>) override {}
    void OnIceCandidate(const webrtc::IceCandidate*) override {}

    void OnIceGatheringChange(webrtc::PeerConnectionInterface::IceGatheringState state) override {
        if (state == webrtc::PeerConnectionInterface::kIceGatheringComplete) gathered.open();
    }

    void OnConnectionChange(webrtc::PeerConnectionInterface::PeerConnectionState state) override {
        using State = webrtc::PeerConnectionInterface::PeerConnectionState;
        KannuCallLinkState reported;
        switch (state) {
        case State::kConnected:
            reported = KANNU_CALL_LINK_CONNECTED;
            break;
        case State::kFailed:
            reported = KANNU_CALL_LINK_FAILED;
            break;
        // WebRTC keeps trying a link that lost its packets, and reports failed when it gives up.
        case State::kConnecting:
        case State::kDisconnected:
            reported = KANNU_CALL_LINK_CONNECTING;
            break;
        default:
            return;
        }
        std::lock_guard lock(mutex_);
        if (!closed_ && onLink_) onLink_(context_, link_.c_str(), reported);
    }

    // After this returns, the engine's callback hears nothing more of the link.
    void close() {
        std::lock_guard lock(mutex_);
        closed_ = true;
    }

    Gate gathered;

private:
    std::string link_;
    KannuCallLinkCallback onLink_;
    void* context_;
    std::mutex mutex_;
    bool closed_ = false;
};

struct Link {
    webrtc::scoped_refptr<webrtc::PeerConnectionInterface> connection;
    std::unique_ptr<LinkObserver> observer;

    ~Link() {
        if (observer) observer->close();
        if (connection) connection->Close();
    }
};

std::string keepingLoopbackCandidates(const std::string& sdp) {
    std::istringstream lines(sdp);
    std::string out;
    std::string line;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("a=candidate:", 0) == 0) {
            std::istringstream fields(line);
            std::string field;
            std::vector<std::string> all;
            while (fields >> field) all.push_back(field);
            if (all.size() <= 4 || (all[4] != "127.0.0.1" && all[4] != "::1")) continue;
        }
        out += line;
        out += "\r\n";
    }
    return out;
}

bool sameName(const std::string& left, const char* right) {
    return left.size() == std::strlen(right) &&
           std::equal(left.begin(), left.end(), right, [](char a, char b) {
               return std::tolower(static_cast<unsigned char>(a)) ==
                      std::tolower(static_cast<unsigned char>(b));
           });
}

}  // namespace

struct KannuCallEngine {
    KannuCallAudio audio = KANNU_CALL_AUDIO_DEVICES;
    bool loopbackOnly = false;
    std::vector<std::string> stunServers;
    milliseconds gatheringTimeout{2000};
    KannuCallLinkCallback onLink = nullptr;
    void* context = nullptr;

    std::unique_ptr<webrtc::Thread> network;
    std::unique_ptr<webrtc::Thread> worker;
    std::unique_ptr<webrtc::Thread> signaling;

    // Guards the members below. Never held while waiting on WebRTC.
    std::mutex mutex;
    webrtc::scoped_refptr<webrtc::PeerConnectionFactoryInterface> factory;
    webrtc::scoped_refptr<webrtc::AudioTrackInterface> track;
    std::map<std::string, std::shared_ptr<Link>> links;

    KannuCallStatus start(char** error);
    void stop();
    void setMuted(bool muted);
    KannuCallStatus offer(const std::string& id, char** sdp, char** error);
    KannuCallStatus answer(const std::string& id, const std::string& offer, char** sdp,
                           char** error);
    KannuCallStatus accept(const std::string& id, const std::string& answer, char** error);
    void close(const std::string& id);
    KannuCallStatus counters(const std::string& id, uint64_t* sent, uint64_t* received);

private:
    std::shared_ptr<Link> open(const std::string& id, bool offering, std::string& error);
    void preferScreenCodecs(webrtc::RtpTransceiverInterface& transceiver);
    std::optional<std::string> describe(const std::shared_ptr<Link>& link, bool offering,
                                        std::string& error);
    bool isCurrent(const std::string& id, const std::shared_ptr<Link>& link);
};

KannuCallStatus KannuCallEngine::start(char** error) {
    std::lock_guard lock(mutex);
    if (factory) return KANNU_CALL_OK;

    const webrtc::Environment environment = webrtc::CreateEnvironment();
    auto device = worker->BlockingCall([&]() -> webrtc::scoped_refptr<webrtc::AudioDeviceModule> {
        if (audio == KANNU_CALL_AUDIO_SILENT)
            return webrtc::make_ref_counted<kannu_webrtc::SilentAudioDevice>();
        return webrtc::CreateAudioDeviceModule(
            environment, webrtc::AudioDeviceModule::kPlatformDefaultAudio);
    });
    if (!device) return failed(error, "WebRTC made no audio device module");

    // Echo cancellation and the rest for a microphone; silence needs none.
    webrtc::scoped_refptr<webrtc::AudioProcessing> processing;
    if (audio == KANNU_CALL_AUDIO_DEVICES)
        processing = webrtc::BuiltinAudioProcessingBuilder().Build(environment);

    auto made = webrtc::CreatePeerConnectionFactory(
        network.get(), worker.get(), signaling.get(), device,
        webrtc::CreateBuiltinAudioEncoderFactory(), webrtc::CreateBuiltinAudioDecoderFactory(),
        std::make_unique<webrtc::VideoEncoderFactoryTemplate<
            webrtc::OpenH264EncoderTemplateAdapter, webrtc::LibvpxVp8EncoderTemplateAdapter>>(),
        std::make_unique<webrtc::VideoDecoderFactoryTemplate<
            webrtc::OpenH264DecoderTemplateAdapter, webrtc::LibvpxVp8DecoderTemplateAdapter>>(),
        nullptr, processing);
    if (!made) return failed(error, "WebRTC made no peer connection factory");

    if (audio == KANNU_CALL_AUDIO_DEVICES &&
        worker->BlockingCall([&] { return device->RecordingDevices(); }) <= 0)
        return failed(error, "no device to record from", KANNU_CALL_NO_MICROPHONE);

    if (loopbackOnly) {
        // Loopback is the one kind WebRTC ignores by default. An adapter whose kind WebRTC
        // cannot tell is not ignored, so describe() also drops its candidates.
        webrtc::PeerConnectionFactoryInterface::Options options;
        options.disable_network_monitor = true;
        options.network_ignore_mask = webrtc::ADAPTER_TYPE_ETHERNET | webrtc::ADAPTER_TYPE_WIFI |
                                      webrtc::ADAPTER_TYPE_CELLULAR | webrtc::ADAPTER_TYPE_VPN;
        made->SetOptions(options);
    }

    auto source = made->CreateAudioSource(webrtc::AudioOptions());
    track = made->CreateAudioTrack("audio", source.get());
    factory = made;
    return KANNU_CALL_OK;
}

void KannuCallEngine::stop() {
    std::map<std::string, std::shared_ptr<Link>> closing;
    webrtc::scoped_refptr<webrtc::PeerConnectionFactoryInterface> released;
    {
        std::lock_guard lock(mutex);
        closing.swap(links);
        track = nullptr;
        released = std::move(factory);
    }
    closing.clear();
}

void KannuCallEngine::setMuted(bool muted) {
    std::lock_guard lock(mutex);
    if (track) track->set_enabled(!muted);
}

std::shared_ptr<Link> KannuCallEngine::open(const std::string& id, bool offering,
                                            std::string& error) {
    webrtc::scoped_refptr<webrtc::PeerConnectionFactoryInterface> factory;
    webrtc::scoped_refptr<webrtc::AudioTrackInterface> track;
    std::shared_ptr<Link> replaced;
    {
        std::lock_guard lock(mutex);
        factory = this->factory;
        track = this->track;
        if (auto found = links.find(id); found != links.end()) {
            replaced = std::move(found->second);
            links.erase(found);
        }
    }
    replaced.reset();
    if (!factory) return nullptr;

    webrtc::PeerConnectionInterface::RTCConfiguration configuration;
    configuration.sdp_semantics = webrtc::SdpSemantics::kUnifiedPlan;
    configuration.bundle_policy = webrtc::PeerConnectionInterface::kBundlePolicyMaxBundle;
    configuration.rtcp_mux_policy = webrtc::PeerConnectionInterface::kRtcpMuxPolicyRequire;
    configuration.tcp_candidate_policy = webrtc::PeerConnectionInterface::kTcpCandidatePolicyDisabled;
    configuration.continual_gathering_policy = webrtc::PeerConnectionInterface::GATHER_ONCE;
    if (!stunServers.empty()) {
        webrtc::PeerConnectionInterface::IceServer server;
        server.urls = stunServers;
        configuration.servers.push_back(server);
    }

    auto link = std::make_shared<Link>();
    link->observer = std::make_unique<LinkObserver>(id, onLink, context);
    webrtc::PeerConnectionDependencies dependencies(link->observer.get());
    auto connection = factory->CreatePeerConnectionOrError(configuration, std::move(dependencies));
    if (!connection.ok()) {
        error = std::string("WebRTC could not open a link: ") + connection.error().message();
        return nullptr;
    }
    link->connection = connection.MoveValue();
    // One transceiver that sends this device's audio and receives the other's. On an answering
    // link the offer's audio section takes it over.
    if (auto added = link->connection->AddTrack(track, {"kannu"}); !added.ok()) {
        error = std::string("WebRTC took no audio track: ") + added.error().message();
        return nullptr;
    }
    if (offering) {
        // The video section of src/docs/design.md's Screen sharing, open both ways from the
        // start. This device sends nothing on it.
        webrtc::RtpTransceiverInit both;
        both.direction = webrtc::RtpTransceiverDirection::kSendRecv;
        auto video = link->connection->AddTransceiver(webrtc::MediaType::VIDEO, both);
        if (video.ok()) preferScreenCodecs(*video.value());
    }

    std::lock_guard lock(mutex);
    links[id] = link;
    return link;
}

// H.264 first, then VP8, with the entries that resend and protect their packets, as the Mac
// offers them. Without the other codecs a description stays far below what one group event may
// carry.
void KannuCallEngine::preferScreenCodecs(webrtc::RtpTransceiverInterface& transceiver) {
    webrtc::scoped_refptr<webrtc::PeerConnectionFactoryInterface> factory;
    {
        std::lock_guard lock(mutex);
        factory = this->factory;
    }
    if (!factory) return;
    const auto all = factory->GetRtpReceiverCapabilities(webrtc::MediaType::VIDEO).codecs;
    std::vector<webrtc::RtpCodecCapability> chosen;
    for (const char* name : {"H264", "VP8", "rtx", "red", "ulpfec"})
        for (const auto& codec : all)
            if (sameName(codec.name, name)) chosen.push_back(codec);
    transceiver.SetCodecPreferences(chosen);
}

bool KannuCallEngine::isCurrent(const std::string& id, const std::shared_ptr<Link>& link) {
    std::lock_guard lock(mutex);
    auto found = links.find(id);
    return found != links.end() && found->second == link;
}

// Makes the offer or the answer, sets it as the local description and returns it once every
// candidate is in it, or after the gathering timeout with the ones found by then.
std::optional<std::string> KannuCallEngine::describe(const std::shared_ptr<Link>& link,
                                                     bool offering, std::string& error) {
    auto make = webrtc::make_ref_counted<MakeObserver>();
    if (offering)
        link->connection->CreateOffer(make.get(), {});
    else
        link->connection->CreateAnswer(make.get(), {});
    auto made = make->result.wait(stepTimeout);
    if (!made || !made->description) {
        error = made ? "WebRTC made no description: " + made->error : "WebRTC made no description";
        return std::nullopt;
    }
    auto setting = webrtc::make_ref_counted<SetLocalObserver>();
    link->connection->SetLocalDescription(std::move(made->description), setting);
    auto set = setting->result.wait(stepTimeout);
    if (!set || !set->empty()) {
        error = "WebRTC refused its own description: " + set.value_or("timed out");
        return std::nullopt;
    }
    link->observer->gathered.wait(gatheringTimeout);
    std::string sdp;
    const auto* local = link->connection->local_description();
    if (!local || !local->ToString(&sdp)) {
        error = "WebRTC made no session description";
        return std::nullopt;
    }
    return loopbackOnly ? keepingLoopbackCandidates(sdp) : sdp;
}

KannuCallStatus KannuCallEngine::offer(const std::string& id, char** sdp, char** error) {
    std::string problem;
    auto link = open(id, true, problem);
    if (!link) return problem.empty() ? KANNU_CALL_NOT_STARTED : failed(error, problem);
    auto described = describe(link, true, problem);
    if (!described) {
        close(id);
        return failed(error, problem);
    }
    if (!isCurrent(id, link)) return failed(error, "the link was closed");
    *sdp = copied(*described);
    return KANNU_CALL_OK;
}

KannuCallStatus KannuCallEngine::answer(const std::string& id, const std::string& offer,
                                        char** sdp, char** error) {
    std::string problem;
    auto link = open(id, false, problem);
    if (!link) return problem.empty() ? KANNU_CALL_NOT_STARTED : failed(error, problem);
    auto remote = webrtc::CreateSessionDescription(webrtc::SdpType::kOffer, offer);
    if (!remote) {
        close(id);
        return failed(error, "not a session description");
    }
    auto setting = webrtc::make_ref_counted<SetRemoteObserver>();
    link->connection->SetRemoteDescription(std::move(remote), setting);
    auto set = setting->result.wait(stepTimeout);
    if (!set || !set->empty()) {
        close(id);
        return failed(error, "WebRTC refused the offer: " + set.value_or("timed out"));
    }
    // The answer uses the video section the offer made: a transceiver added here would get a
    // section of its own. An offer without one leaves the link without it.
    for (const auto& transceiver : link->connection->GetTransceivers()) {
        if (transceiver->media_type() != webrtc::MediaType::VIDEO || transceiver->stopped())
            continue;
        transceiver->SetDirectionWithError(webrtc::RtpTransceiverDirection::kSendRecv);
        preferScreenCodecs(*transceiver);
        break;
    }
    auto described = describe(link, false, problem);
    if (!described) {
        close(id);
        return failed(error, problem);
    }
    if (!isCurrent(id, link)) return failed(error, "the link was closed");
    *sdp = copied(*described);
    return KANNU_CALL_OK;
}

KannuCallStatus KannuCallEngine::accept(const std::string& id, const std::string& answer,
                                        char** error) {
    std::shared_ptr<Link> link;
    {
        std::lock_guard lock(mutex);
        if (auto found = links.find(id); found != links.end()) link = found->second;
    }
    if (!link) return failed(error, "no such link", KANNU_CALL_NO_SUCH_LINK);
    auto remote = webrtc::CreateSessionDescription(webrtc::SdpType::kAnswer, answer);
    if (!remote) return failed(error, "not a session description");
    auto setting = webrtc::make_ref_counted<SetRemoteObserver>();
    link->connection->SetRemoteDescription(std::move(remote), setting);
    auto set = setting->result.wait(stepTimeout);
    if (!set || !set->empty())
        return failed(error, "WebRTC refused the answer: " + set.value_or("timed out"));
    return KANNU_CALL_OK;
}

void KannuCallEngine::close(const std::string& id) {
    std::shared_ptr<Link> closing;
    {
        std::lock_guard lock(mutex);
        auto found = links.find(id);
        if (found == links.end()) return;
        closing = std::move(found->second);
        links.erase(found);
    }
}

KannuCallStatus KannuCallEngine::counters(const std::string& id, uint64_t* sent,
                                          uint64_t* received) {
    std::shared_ptr<Link> link;
    {
        std::lock_guard lock(mutex);
        if (auto found = links.find(id); found != links.end()) link = found->second;
    }
    if (!link) return KANNU_CALL_NO_SUCH_LINK;
    auto stats = webrtc::make_ref_counted<StatsObserver>();
    link->connection->GetStats(stats.get());
    auto counted = stats->result.wait(stepTimeout);
    if (!counted) return KANNU_CALL_FAILED;
    if (sent) *sent = counted->sent;
    if (received) *received = counted->received;
    return KANNU_CALL_OK;
}

KANNU_EXPORT void kannu_call_string_free(char* text) {
    std::free(text);
}

KANNU_EXPORT KannuCallEngine* kannu_call_engine_new(const KannuCallOptions* options,
                                                    KannuCallLinkCallback on_link,
                                                    void* context) {
    static const bool ssl = webrtc::InitializeSSL();
    (void)ssl;
    auto engine = std::make_unique<KannuCallEngine>();
    if (options) {
        engine->audio = options->audio;
        engine->loopbackOnly = options->loopback_only != 0;
        for (size_t i = 0; i < options->stun_server_count; ++i)
            if (options->stun_servers[i]) engine->stunServers.emplace_back(options->stun_servers[i]);
        if (options->gathering_timeout_ms > 0)
            engine->gatheringTimeout = milliseconds(options->gathering_timeout_ms);
    }
    engine->onLink = on_link;
    engine->context = context;
    engine->network = webrtc::Thread::CreateWithSocketServer();
    engine->worker = webrtc::Thread::Create();
    engine->signaling = webrtc::Thread::Create();
    engine->network->SetName("kannu-network", nullptr);
    engine->worker->SetName("kannu-worker", nullptr);
    engine->signaling->SetName("kannu-signaling", nullptr);
    if (!engine->network->Start() || !engine->worker->Start() || !engine->signaling->Start())
        return nullptr;
    return engine.release();
}

KANNU_EXPORT void kannu_call_engine_free(KannuCallEngine* engine) {
    if (!engine) return;
    engine->stop();
    engine->signaling->Stop();
    engine->worker->Stop();
    engine->network->Stop();
    delete engine;
}

KANNU_EXPORT KannuCallStatus kannu_call_engine_start(KannuCallEngine* engine, char** error) {
    return engine->start(error);
}

KANNU_EXPORT void kannu_call_engine_stop(KannuCallEngine* engine) {
    engine->stop();
}

KANNU_EXPORT void kannu_call_engine_set_muted(KannuCallEngine* engine, int muted) {
    engine->setMuted(muted != 0);
}

KANNU_EXPORT KannuCallStatus kannu_call_engine_offer(KannuCallEngine* engine, const char* link,
                                                     char** sdp, char** error) {
    return engine->offer(link, sdp, error);
}

KANNU_EXPORT KannuCallStatus kannu_call_engine_answer(KannuCallEngine* engine, const char* link,
                                                      const char* offer, char** sdp,
                                                      char** error) {
    return engine->answer(link, offer, sdp, error);
}

KANNU_EXPORT KannuCallStatus kannu_call_engine_accept(KannuCallEngine* engine, const char* link,
                                                      const char* answer, char** error) {
    return engine->accept(link, answer, error);
}

KANNU_EXPORT void kannu_call_engine_close(KannuCallEngine* engine, const char* link) {
    engine->close(link);
}

KANNU_EXPORT KannuCallStatus kannu_call_engine_audio_counters(KannuCallEngine* engine,
                                                              const char* link, uint64_t* sent,
                                                              uint64_t* received) {
    return engine->counters(link, sent, received);
}
