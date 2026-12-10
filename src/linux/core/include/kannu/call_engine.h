#pragma once

#include <functional>
#include <memory>
#include <string>

#include "kannu/chat_service.h"

namespace kannu {

enum class CallLinkState { connecting, connected, failed };

struct CallLinkUpdate {
    std::string link;
    CallLinkState state = CallLinkState::connecting;

    bool operator==(const CallLinkUpdate&) const = default;
};

// The media side of a voice room: one direct link per other device. VoiceRoom decides which links
// exist and carries the session descriptions; the engine knows nothing of groups or members.
// WebRTCCallEngine is the real one, tests use a fake. Every call blocks, and throws Error.
class CallEngine {
public:
    virtual ~CallEngine() = default;

    // Throws Error::Code::microphoneUnavailable where there is nothing to record from.
    virtual void start() = 0;
    // Closes every link and releases the audio device.
    virtual void stop() = 0;
    virtual void setMuted(bool muted) = 0;

    // Opens a link and returns its offer, complete with this device's network candidates.
    virtual std::string offer(const std::string& link) = 0;
    // Opens a link from the other device's offer and returns the answer, complete as above.
    virtual std::string answer(const std::string& link, const std::string& offer) = 0;
    virtual void accept(const std::string& answer, const std::string& link) = 0;
    virtual void close(const std::string& link) = 0;

    // Every change of a link's state, on a thread of the engine's own.
    virtual std::unique_ptr<Subscription> updates(
        std::function<void(const CallLinkUpdate&)> onUpdate) = 0;
};

}  // namespace kannu
