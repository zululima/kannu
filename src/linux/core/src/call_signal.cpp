#include "kannu/call_signal.h"

#include <cstdio>
#include <random>

#include "json.h"

namespace kannu {

std::uint64_t CallSignal::kind() const {
    switch (type) {
    case Type::join:
        return joinKind;
    case Type::leave:
        return leaveKind;
    case Type::offer:
        return offerKind;
    case Type::answer:
        break;
    }
    return answerKind;
}

std::string CallSignal::content(const std::string& session) const {
    using json::quoted;
    std::string out = "{";
    if (type == Type::offer || type == Type::answer) {
        out += "\"link\":" + quoted(link) + ",\"sdp\":" + quoted(sdp) + ",";
        out += "\"session\":" + quoted(session) + ",";
        out += "\"to\":{\"account\":" + quoted(to.accountId) +
               ",\"session\":" + quoted(to.sessionId) + "},";
    } else {
        out += "\"session\":" + quoted(session) + ",";
    }
    out += "\"v\":" + std::to_string(version) + "}";
    return out;
}

namespace {

// A key that is absent or null counts as missing, as Swift's decodeIfPresent has it. A key of
// another type makes the whole event malformed.
struct Field {
    bool isMalformed = false;
    const json::Value* value = nullptr;
};

Field field(const json::Value& object, const std::string& key) {
    const json::Value* value = object.member(key);
    if (!value || value->isNull()) return {};
    return {false, value};
}

std::optional<std::string> text(const json::Value& object, const std::string& key, bool& bad) {
    Field found = field(object, key);
    if (!found.value) return std::nullopt;
    if (!found.value->string()) {
        bad = true;
        return std::nullopt;
    }
    return *found.value->string();
}

}  // namespace

std::optional<ParsedCallSignal> CallSignal::parse(std::uint64_t kind,
                                                    const std::string& content) {
    if (kind < joinKind || kind > answerKind) return std::nullopt;
    auto wire = json::parse(content);
    if (!wire || !wire->object()) return std::nullopt;
    const json::Value* v = field(*wire, "v").value;
    if (!v || !v->number() || *v->number() != version) return std::nullopt;
    bool bad = false;
    auto session = text(*wire, "session", bad);
    auto link = text(*wire, "link", bad);
    auto sdp = text(*wire, "sdp", bad);
    std::optional<CallPeer> target;
    if (const json::Value* to = field(*wire, "to").value) {
        auto account = to->object() ? text(*to, "account", bad) : std::nullopt;
        auto toSession = to->object() ? text(*to, "session", bad) : std::nullopt;
        if (!account || !toSession) return std::nullopt;
        target = CallPeer{*account, *toSession};
    }
    if (bad || !session || !isId(*session)) return std::nullopt;
    switch (kind) {
    case joinKind:
        return ParsedCallSignal{*session, join()};
    case leaveKind:
        return ParsedCallSignal{*session, leave()};
    default:
        break;
    }
    if (!target || target->accountId.empty() || !isId(target->sessionId) || !link ||
        !isId(*link) || !sdp || sdp->empty() || sdp->size() > maxDescriptionBytes)
        return std::nullopt;
    if (kind == offerKind) return ParsedCallSignal{*session, offer(*target, *link, *sdp)};
    return ParsedCallSignal{*session, answer(*target, *link, *sdp)};
}

std::string CallSignal::randomId() {
    std::random_device random;
    const auto value = (static_cast<unsigned long long>(random()) << 32) | random();
    char out[17];
    std::snprintf(out, sizeof out, "%016llx", value);
    return out;
}

bool CallSignal::isId(const std::string& text) {
    if (text.size() != 16) return false;
    for (const char c : text)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

}  // namespace kannu
