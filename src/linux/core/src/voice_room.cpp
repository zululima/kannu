#include "kannu/voice_room.h"

#include <algorithm>
#include <cstdlib>
#include <tuple>

#include "kannu/listeners.h"

namespace kannu {

namespace {

Timestamp systemNow() {
    return static_cast<Timestamp>(
        std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch())
            .count());
}

std::string shortId(const std::string& accountId) {
    return accountId.substr(0, 8);
}

const char* stateName(CallLinkState state) {
    switch (state) {
    case CallLinkState::connecting:
        return "connecting";
    case CallLinkState::connected:
        return "connected";
    case CallLinkState::failed:
        break;
    }
    return "failed";
}

bool inOrder(const VoiceRoom::Participant& left, const VoiceRoom::Participant& right) {
    static const std::string none;
    const std::string& leftName = left.name ? *left.name : none;
    const std::string& rightName = right.name ? *right.name : none;
    return std::tie(leftName, left.id) < std::tie(rightName, right.id);
}

}  // namespace

VoiceRoom::VoiceRoom(Account account, std::shared_ptr<ChatService> service,
                     std::shared_ptr<CallEngine> engine, Timing timing, Clock now, MakeId makeId)
    : account_(std::move(account)),
      service_(std::move(service)),
      engine_(std::move(engine)),
      timing_(timing),
      now_(now ? std::move(now) : Clock(systemNow)),
      makeId_(makeId ? std::move(makeId) : MakeId(CallSignal::randomId)),
      listeners_(std::make_shared<Listeners<State>>()) {
    events_ = service_->groupEvents([this](const GroupEvent& event) { handle(event); });
    engineUpdates_ = engine_->updates([this](const CallLinkUpdate& update) { apply(update); });
}

VoiceRoom::~VoiceRoom() {
    events_.reset();
    engineUpdates_.reset();
    try {
        leave();
    } catch (...) {
    }
    std::vector<std::pair<std::thread, std::shared_ptr<bool>>> running;
    {
        std::lock_guard lock(tasksMutex_);
        isStopping_ = true;
        running.swap(tasks_);
    }
    stopping_.notify_all();
    for (auto& [thread, done] : running) thread.join();
}

void VoiceRoom::setLog(std::function<void(const std::string&)> log) {
    std::lock_guard lock(logMutex_);
    log_ = std::move(log);
}

VoiceRoom::State VoiceRoom::state() {
    std::lock_guard lock(mutex_);
    return state_;
}

std::unique_ptr<Subscription> VoiceRoom::changes(std::function<void(const State&)> onChange) {
    return listeners_->add(std::move(onChange));
}

void VoiceRoom::join(const std::string& groupId) {
    {
        std::lock_guard lock(mutex_);
        if (state_.isJoining || state_.joinedGroupId == groupId) return;
        state_.isJoining = true;
        publish();
    }
    struct Joined {
        VoiceRoom* room;
        ~Joined() {
            std::lock_guard lock(room->mutex_);
            room->state_.isJoining = false;
            room->publish();
        }
    } joined{this};

    leave();
    Members list;
    try {
        list = memberList(groupId);
        engine_->start();
    } catch (const std::exception& error) {
        note(std::string("join failed before sending: ") + error.what());
        throw;
    }
    const std::string sessionId = makeId_();
    {
        std::lock_guard lock(mutex_);
        members_[groupId] = std::move(list);
        ownSessions_.insert(sessionId);
        session_ = sessionId;
        state_.joinedGroupId = groupId;
        hints_.erase(groupId);
        publish();
    }
    try {
        send(CallSignal::join(), sessionId, groupId);
    } catch (...) {
        leave();
        throw;
    }
}

void VoiceRoom::leave() {
    std::string groupId;
    std::string sessionId;
    {
        std::lock_guard lock(mutex_);
        if (!state_.joinedGroupId || !session_) return;
        groupId = *state_.joinedGroupId;
        sessionId = *session_;
        std::set<CallPeer> connected;
        for (const auto& [peer, link] : links_)
            if (link.state == CallLinkState::connected) connected.insert(peer);
        endRoom();
        hints_[groupId] = std::move(connected);
        publish();
    }
    engine_->stop();
    try {
        send(CallSignal::leave(), sessionId, groupId);
    } catch (...) {
    }
}

void VoiceRoom::setMuted(bool muted) {
    {
        std::lock_guard lock(mutex_);
        if (!state_.joinedGroupId) return;
        state_.isMuted = muted;
        publish();
    }
    engine_->setMuted(muted);
}

// Events from the group

void VoiceRoom::handle(const GroupEvent& event) {
    if (event.accountId != account_.id) return;
    const std::string& groupId = event.groupId;
    if (!std::holds_alternative<GroupMessage>(event.payload)) {
        {
            std::lock_guard lock(mutex_);
            if (!members_.contains(groupId)) return;
        }
        Members list;
        try {
            list = memberList(groupId);
        } catch (...) {
            return;
        }
        bool removed = false;
        {
            std::lock_guard lock(mutex_);
            members_[groupId] = std::move(list);
            removed = dropNonMembers(groupId);
        }
        // Removed from the group: nothing this device sends would reach it any more.
        if (removed) engine_->stop();
        return;
    }

    const auto& message = std::get<GroupMessage>(event.payload);
    auto parsed = CallSignal::parse(message.kind, message.content);
    if (!parsed) return;
    const CallPeer peer{message.senderId, parsed->session};
    {
        // Marmot may hand a device its own events back.
        std::lock_guard lock(mutex_);
        if (peer.accountId == account_.id && ownSessions_.contains(peer.sessionId)) return;
    }
    const auto age = static_cast<long long>(now_()) - static_cast<long long>(message.sentAt);
    note("got " + std::to_string(message.kind) + " from " + shortId(peer.accountId) + "/" +
         peer.sessionId + ", " + std::to_string(age) + " s old");
    if (!isMember(peer.accountId, groupId)) {
        note("dropped: " + shortId(peer.accountId) + " is not a member");
        return;
    }
    std::lock_guard lock(mutex_);
    receive(parsed->signal, peer, groupId, message.sentAt);
}

void VoiceRoom::receive(const CallSignal& signal, const CallPeer& peer,
                        const std::string& groupId, Timestamp sentAt) {
    if (signal.type == CallSignal::Type::leave) {
        gone_.insert(peer);
        if (auto found = hints_.find(groupId); found != hints_.end()) found->second.erase(peer);
        if (state_.joinedGroupId == groupId) closeLink(peer);
        publish();
        return;
    }
    const long long age = static_cast<long long>(now_()) - static_cast<long long>(sentAt);
    if (std::llabs(age) > timing_.maxEventAge.count() || gone_.contains(peer)) {
        note("dropped: too old, or its sender has left");
        return;
    }
    if (state_.joinedGroupId != groupId || !session_) {
        hints_[groupId].insert(peer);
        publish();
        return;
    }
    const CallPeer me{account_.id, *session_};
    if (signal.type == CallSignal::Type::offer && signal.to == me)
        receiveOffer(signal.sdp, signal.link, peer, me);
    else if (signal.type == CallSignal::Type::answer && signal.to == me)
        receiveAnswer(signal.sdp, signal.link, peer);
    // Any fresh event shows its sender is in the room, also when its join never arrived.
    if (!links_.contains(peer)) startOffer(peer);
}

void VoiceRoom::startOffer(const CallPeer& peer) {
    Link link{makeId_(), "link-" + std::to_string(++nextEngineLink_), Link::Phase::offering};
    open(link, peer);
    negotiate(link, peer, [engine = engine_, link, peer] {
        return CallSignal::offer(peer, link.id, engine->offer(link.engineId));
    });
}

void VoiceRoom::receiveOffer(const std::string& sdp, const std::string& linkId,
                             const CallPeer& peer, const CallPeer& me) {
    if (auto existing = links_.find(peer); existing != links_.end()) {
        if (existing->second.id == linkId) return;
        // Both devices offered. The offer of the lower one stands while it can still be answered.
        if (existing->second.phase == Link::Phase::offering &&
            existing->second.state != CallLinkState::failed && me < peer)
            return;
        closeLink(peer);
    }
    Link link{linkId, "link-" + std::to_string(++nextEngineLink_), Link::Phase::answering};
    open(link, peer);
    negotiate(link, peer, [engine = engine_, link, peer, sdp] {
        return CallSignal::answer(peer, link.id, engine->answer(link.engineId, sdp));
    });
}

void VoiceRoom::receiveAnswer(const std::string& sdp, const std::string& linkId,
                              const CallPeer& peer) {
    auto found = links_.find(peer);
    if (found == links_.end() || found->second.id != linkId ||
        found->second.phase != Link::Phase::offering)
        return;
    found->second.phase = Link::Phase::established;
    spawn([this, engineId = found->second.engineId, sdp] {
        try {
            engine_->accept(sdp, engineId);
        } catch (const std::exception& error) {
            note(std::string("the answer was refused: ") + error.what());
            std::lock_guard lock(mutex_);
            fail(engineId);
        }
    });
}

void VoiceRoom::open(const Link& link, const CallPeer& peer) {
    links_[peer] = link;
    publish();
    after(timing_.connectTimeout, [this, peer, engineId = link.engineId] {
        std::lock_guard lock(mutex_);
        auto found = links_.find(peer);
        if (found != links_.end() && found->second.engineId == engineId &&
            !found->second.hasConnected)
            fail(engineId);
    });
}

// Asks the engine for the link's description and sends it, unless the link was closed or
// replaced while the engine gathered its candidates.
void VoiceRoom::negotiate(const Link& link, const CallPeer& peer,
                          std::function<CallSignal()> describe) {
    if (!state_.joinedGroupId || !session_) return;
    spawn([this, link, peer, describe = std::move(describe), groupId = *state_.joinedGroupId,
           session = *session_] {
        auto isCurrent = [&] {
            auto found = links_.find(peer);
            return found != links_.end() && found->second.engineId == link.engineId;
        };
        try {
            const CallSignal signal = describe();
            {
                std::lock_guard lock(mutex_);
                if (!isCurrent()) {
                    // Closed while the engine worked: its close may have come before the link.
                    spawn([this, engineId = link.engineId] { engine_->close(engineId); });
                    return;
                }
            }
            send(signal, session, groupId);
            std::lock_guard lock(mutex_);
            if (isCurrent() && link.phase == Link::Phase::answering)
                links_[peer].phase = Link::Phase::established;
        } catch (const std::exception& error) {
            note("link to " + shortId(peer.accountId) + " failed while negotiating: " +
                 error.what());
            std::lock_guard lock(mutex_);
            fail(link.engineId);
        }
    });
}

// Links

void VoiceRoom::apply(const CallLinkUpdate& update) {
    std::lock_guard lock(mutex_);
    auto found = std::find_if(links_.begin(), links_.end(),
                              [&](const auto& entry) { return entry.second.engineId == update.link; });
    if (found == links_.end()) return;
    found->second.state = update.state;
    if (update.state == CallLinkState::connected) found->second.hasConnected = true;
    note("link to " + shortId(found->first.accountId) + " is " + stateName(update.state));
    publish();
}

void VoiceRoom::fail(const std::string& engineId) {
    auto found = std::find_if(links_.begin(), links_.end(),
                              [&](const auto& entry) { return entry.second.engineId == engineId; });
    if (found == links_.end()) return;
    found->second.state = CallLinkState::failed;
    note("link to " + shortId(found->first.accountId) + " failed");
    publish();
    spawn([this, engineId] { engine_->close(engineId); });
}

void VoiceRoom::closeLink(const CallPeer& peer) {
    auto found = links_.find(peer);
    if (found == links_.end()) return;
    spawn([this, engineId = found->second.engineId] { engine_->close(engineId); });
    links_.erase(found);
}

void VoiceRoom::endRoom() {
    state_.joinedGroupId.reset();
    session_.reset();
    links_.clear();
    state_.isMuted = false;
}

// Members

VoiceRoom::Members VoiceRoom::memberList(const std::string& groupId) {
    Members list;
    for (auto& member : service_->members(groupId, account_)) {
        const std::string id = member.id;
        list.emplace(id, std::move(member));
    }
    return list;
}

bool VoiceRoom::isMember(const std::string& accountId, const std::string& groupId) {
    {
        std::lock_guard lock(mutex_);
        auto group = members_.find(groupId);
        if (group != members_.end() && group->second.contains(accountId)) return true;
    }
    Members list;
    try {
        list = memberList(groupId);
    } catch (...) {
        return false;
    }
    const bool found = list.contains(accountId);
    std::lock_guard lock(mutex_);
    members_[groupId] = std::move(list);
    return found;
}

bool VoiceRoom::dropNonMembers(const std::string& groupId) {
    const Members& current = members_[groupId];
    if (auto hinted = hints_.find(groupId); hinted != hints_.end())
        std::erase_if(hinted->second,
                      [&](const CallPeer& peer) { return !current.contains(peer.accountId); });
    bool removed = false;
    if (state_.joinedGroupId == groupId) {
        if (!current.contains(account_.id)) {
            endRoom();
            removed = true;
        } else {
            std::vector<CallPeer> leaving;
            for (const auto& [peer, link] : links_)
                if (!current.contains(peer.accountId)) leaving.push_back(peer);
            for (const auto& peer : leaving) closeLink(peer);
        }
    }
    publish();
    return removed;
}

// Helpers

void VoiceRoom::send(const CallSignal& signal, const std::string& session,
                     const std::string& groupId) {
    const std::string content = signal.content(session);
    try {
        service_->sendGroupEvent(signal.kind(), content, {}, groupId, account_);
        note("sent " + std::to_string(signal.kind()) + " as " + session + ", " +
             std::to_string(content.size()) + " bytes");
    } catch (const std::exception& error) {
        note("sending " + std::to_string(signal.kind()) + " failed: " + error.what());
        throw;
    }
}

void VoiceRoom::publish() {
    std::vector<Participant> participants;
    for (const auto& [peer, link] : links_)
        participants.push_back(participant(peer, state_.joinedGroupId, link.state));
    std::sort(participants.begin(), participants.end(), inOrder);
    std::map<std::string, std::vector<Participant>> seen;
    for (const auto& [groupId, peers] : hints_) {
        if (peers.empty()) continue;
        auto& list = seen[groupId];
        for (const auto& peer : peers) list.push_back(participant(peer, groupId, std::nullopt));
        std::sort(list.begin(), list.end(), inOrder);
    }
    state_.participants = std::move(participants);
    state_.seen = std::move(seen);
    listeners_->deliver(state_);
}

VoiceRoom::Participant VoiceRoom::participant(const CallPeer& peer,
                                              const std::optional<std::string>& groupId,
                                              std::optional<CallLinkState> link) const {
    Participant made{peer, std::nullopt, peer.accountId == account_.id, link};
    if (groupId) {
        if (auto group = members_.find(*groupId); group != members_.end())
            if (auto member = group->second.find(peer.accountId); member != group->second.end())
                made.name = member->second.displayName;
    }
    return made;
}

void VoiceRoom::note(const std::string& line) {
    std::lock_guard lock(logMutex_);
    if (log_) log_(line);
}

void VoiceRoom::spawn(std::function<void()> work) {
    std::lock_guard lock(tasksMutex_);
    if (isStopping_) return;
    std::erase_if(tasks_, [](auto& task) {
        if (!*task.second) return false;
        task.first.join();
        return true;
    });
    auto done = std::make_shared<bool>(false);
    tasks_.emplace_back(std::thread([this, work = std::move(work), done] {
                            try {
                                work();
                            } catch (...) {
                            }
                            std::lock_guard lock(tasksMutex_);
                            *done = true;
                        }),
                        done);
}

void VoiceRoom::after(std::chrono::milliseconds delay, std::function<void()> work) {
    spawn([this, delay, work = std::move(work)] {
        {
            std::unique_lock lock(tasksMutex_);
            if (stopping_.wait_for(lock, delay, [this] { return isStopping_; })) return;
        }
        work();
    });
}

}  // namespace kannu
