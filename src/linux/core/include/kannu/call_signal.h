#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace kannu {

// One device in a group's voice room. Marmot authenticates the account of an event's sender and
// nothing about its device, so the session is the device's own claim: a random value it picks at
// every join. Only a device of that account can use it.
struct CallPeer {
    std::string accountId;
    std::string sessionId;

    bool operator==(const CallPeer&) const = default;
    // Byte order, account first, so every platform ranks two peers the same way.
    auto operator<=>(const CallPeer&) const = default;
};

struct ParsedCallSignal;

// The voice room's events as they travel in the group. src/docs/design.md has the spec the
// other platforms implement.
struct CallSignal {
    enum class Type { join, leave, offer, answer };

    static constexpr std::uint64_t joinKind = 4810;
    static constexpr std::uint64_t leaveKind = 4811;
    static constexpr std::uint64_t offerKind = 4812;
    static constexpr std::uint64_t answerKind = 4813;
    static constexpr int version = 1;
    static constexpr std::size_t maxDescriptionBytes = 32768;

    Type type = Type::join;
    // The device an offer or an answer is for, the link's name and the session description.
    CallPeer to;
    std::string link;
    std::string sdp;

    static CallSignal join() { return {Type::join, {}, {}, {}}; }
    static CallSignal leave() { return {Type::leave, {}, {}, {}}; }
    static CallSignal offer(CallPeer to, std::string link, std::string sdp) {
        return {Type::offer, std::move(to), std::move(link), std::move(sdp)};
    }
    static CallSignal answer(CallPeer to, std::string link, std::string sdp) {
        return {Type::answer, std::move(to), std::move(link), std::move(sdp)};
    }

    std::uint64_t kind() const;
    // The event's content: a JSON object with its keys sorted, as the Mac writes it.
    std::string content(const std::string& session) const;

    // Empty for another kind, another version or a malformed event.
    static std::optional<ParsedCallSignal> parse(std::uint64_t kind, const std::string& content);

    // A new session or link name: 8 random bytes in lowercase hex.
    static std::string randomId();
    static bool isId(const std::string& text);

    bool operator==(const CallSignal&) const = default;
};

struct ParsedCallSignal {
    // The sending device's session.
    std::string session;
    CallSignal signal;
};

}  // namespace kannu
