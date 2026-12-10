#pragma once

#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "kannu/call_engine.h"
#include "kannu/call_signal.h"
#include "kannu/chat_service.h"

namespace kannu {

template <typename Value>
class Listeners;

struct VoiceRoomTiming {
    // A join, an offer or an answer older or newer than this by its sender's clock is not
    // acted on.
    std::chrono::seconds maxEventAge{60};
    // A link that has not connected within this time has failed.
    std::chrono::milliseconds connectTimeout{30000};
};

// The voice rooms of one account on this device: the room it is in, its links to the other
// devices there, and who was seen in the rooms it is not in. src/docs/design.md has the rules as
// the spec every platform follows; VoiceRoomModel.swift implements them on the Mac.
class VoiceRoom {
public:
    struct Participant {
        CallPeer id;
        // Empty when the group's member list has no name for the account.
        std::optional<std::string> name;
        bool isOwnAccount = false;
        // Empty for a device seen in a room this device is not in.
        std::optional<CallLinkState> link;

        bool operator==(const Participant&) const = default;
    };

    struct State {
        std::optional<std::string> joinedGroupId;
        bool isJoining = false;
        bool isMuted = false;
        // The other devices in the joined room.
        std::vector<Participant> participants;
        // By group, the devices seen joining a room this device is not in. Only a hint: a device
        // that dropped out without leaving stays listed.
        std::map<std::string, std::vector<Participant>> seen;

        bool operator==(const State&) const = default;
    };

    using Timing = VoiceRoomTiming;

    using Clock = std::function<Timestamp()>;
    using MakeId = std::function<std::string()>;

    // Follows the groups' events and the engine from here on. An empty clock reads the system's,
    // an empty makeId gives CallSignal::randomId.
    VoiceRoom(Account account, std::shared_ptr<ChatService> service,
              std::shared_ptr<CallEngine> engine, Timing timing = Timing(), Clock now = {},
              MakeId makeId = {});
    // Leaves the room it is in, which waits for the leave to be sent.
    ~VoiceRoom();

    VoiceRoom(const VoiceRoom&) = delete;
    VoiceRoom& operator=(const VoiceRoom&) = delete;

    // What it sent, received and dropped, for finding out why a link did not come up. The lines
    // name an account by the first 8 digits of its key and the moments it joined.
    void setLog(std::function<void(const std::string&)> log);

    State state();
    // Every change of the state. The handler runs under the room's lock: it must not call the
    // room.
    std::unique_ptr<Subscription> changes(std::function<void(const State&)> onChange);

    // Each blocks until the engine and the service have answered. join throws Error and leaves
    // the room it is in first.
    void join(const std::string& groupId);
    void leave();
    void setMuted(bool muted);

private:
    struct Link {
        enum class Phase { offering, answering, established };

        // What the two devices call the link in their events. The offering device picked it.
        std::string id;
        // What the engine calls it. Never taken from an event, so no member can aim at another
        // member's link.
        std::string engineId;
        Phase phase = Phase::offering;
        CallLinkState state = CallLinkState::connecting;
        bool hasConnected = false;
    };

    using Members = std::map<std::string, GroupMember>;

    // Called without the lock.
    void handle(const GroupEvent& event);
    Members memberList(const std::string& groupId);
    bool isMember(const std::string& accountId, const std::string& groupId);
    void send(const CallSignal& signal, const std::string& session, const std::string& groupId);
    void apply(const CallLinkUpdate& update);

    // Called with the lock held.
    void receive(const CallSignal& signal, const CallPeer& peer, const std::string& groupId,
                 Timestamp sentAt);
    void startOffer(const CallPeer& peer);
    void receiveOffer(const std::string& sdp, const std::string& linkId, const CallPeer& peer,
                      const CallPeer& me);
    void receiveAnswer(const std::string& sdp, const std::string& linkId, const CallPeer& peer);
    void open(const Link& link, const CallPeer& peer);
    void negotiate(const Link& link, const CallPeer& peer, std::function<CallSignal()> describe);
    void fail(const std::string& engineId);
    void closeLink(const CallPeer& peer);
    void endRoom();
    // True when this account is no longer a member of the room it is in.
    bool dropNonMembers(const std::string& groupId);
    void publish();
    Participant participant(const CallPeer& peer, const std::optional<std::string>& groupId,
                            std::optional<CallLinkState> link) const;
    void note(const std::string& line);

    // Work that waits on the engine or the service runs on threads of the room's own, which the
    // destructor waits for.
    void spawn(std::function<void()> work);
    void after(std::chrono::milliseconds delay, std::function<void()> work);

    const Account account_;
    const std::shared_ptr<ChatService> service_;
    const std::shared_ptr<CallEngine> engine_;
    const Timing timing_;
    const Clock now_;
    const MakeId makeId_;
    const std::shared_ptr<Listeners<State>> listeners_;

    std::mutex logMutex_;
    std::function<void(const std::string&)> log_;

    std::mutex mutex_;
    State state_;
    std::optional<std::string> session_;
    std::set<std::string> ownSessions_;
    std::map<CallPeer, Link> links_;
    std::map<std::string, std::set<CallPeer>> hints_;
    // Devices that said they left. A join of theirs that arrives late is not acted on.
    std::set<CallPeer> gone_;
    std::map<std::string, Members> members_;
    int nextEngineLink_ = 0;

    std::mutex tasksMutex_;
    std::condition_variable stopping_;
    bool isStopping_ = false;
    std::vector<std::pair<std::thread, std::shared_ptr<bool>>> tasks_;

    std::unique_ptr<Subscription> events_;
    std::unique_ptr<Subscription> engineUpdates_;
};

}  // namespace kannu
