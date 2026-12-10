#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "kannu/call_engine.h"
#include "kannu/configuration.h"

namespace kannu {

struct WebRTCCallEngineOptions {
    enum class Audio {
        // The system's microphone and speakers.
        devices,
        // No audio device at all: the engine sends silence and plays nothing. For tests, which
        // must never open the microphone.
        silent,
    };

    std::vector<std::string> stunServers = Configuration::defaultStunServers();
    Audio audio = Audio::devices;
    // Offers only this machine's loopback addresses, so a test stays off the network.
    bool loopbackOnly = false;
    // How long an offer or an answer waits for the device's candidates before it goes out with
    // the ones found so far.
    std::chrono::milliseconds gatheringTimeout{2000};
};

// The call engine on WebRTC, through the C functions of libkannu_webrtc.so. It shares the screen
// of no device and draws none: the video section every description carries stays empty from
// this side, as src/docs/design.md says under The Linux build.
class WebRTCCallEngine final : public CallEngine {
public:
    using Options = WebRTCCallEngineOptions;

    // Audio packets a link has sent and received, as WebRTC's statistics count them.
    struct AudioCounters {
        std::uint64_t packetsSent = 0;
        std::uint64_t packetsReceived = 0;
    };

    WebRTCCallEngine();
    explicit WebRTCCallEngine(Options options);
    ~WebRTCCallEngine() override;

    WebRTCCallEngine(const WebRTCCallEngine&) = delete;
    WebRTCCallEngine& operator=(const WebRTCCallEngine&) = delete;

    void start() override;
    void stop() override;
    void setMuted(bool muted) override;
    std::string offer(const std::string& link) override;
    std::string answer(const std::string& link, const std::string& offer) override;
    void accept(const std::string& answer, const std::string& link) override;
    void close(const std::string& link) override;
    std::unique_ptr<Subscription> updates(
        std::function<void(const CallLinkUpdate&)> onUpdate) override;

    std::optional<AudioCounters> audioCounters(const std::string& link);
    // The links offered or answered and not closed since, in name order.
    std::vector<std::string> openLinks();

    struct Listeners;

private:
    struct Handle;

    std::shared_ptr<Listeners> listeners_;
    std::unique_ptr<Handle> handle_;
    std::mutex mutex_;
    std::set<std::string> open_;
};

}  // namespace kannu
