#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "fake_call_engine.h"
#include "fake_chat_service.h"
#include "kannu/voice_room.h"

// The voice room's rules against a fake engine and a fake group, as VoiceRoomTests.swift has
// them. Alice ranks below Bob and Bob below Carol, as their account names do.
namespace kannu {

void PrintTo(const CallPeer& peer, std::ostream* out) {
    *out << peer.accountId << "/" << peer.sessionId;
}

namespace {

using namespace std::chrono_literals;

const std::string group = "group";
const CallPeer bob{"bob", "00000000000000b0"};
const CallPeer carol{"carol", "00000000000000c0"};

bool eventually(const std::function<bool()>& condition) {
    for (int i = 0; i < 400; ++i) {
        if (condition()) return true;
        std::this_thread::sleep_for(5ms);
    }
    return condition();
}

std::string hex(unsigned long long value) {
    char out[17];
    std::snprintf(out, sizeof out, "%016llx", value);
    return out;
}

// One account's room with its fakes. Events are delivered as the account's own Marmot would
// deliver them.
class Room {
public:
    explicit Room(const std::string& account = "alice", bool joined = true,
                  std::chrono::milliseconds connectTimeout = 30s) {
        const unsigned long long first = account == "alice" ? 0xa0 : 0xc5;
        me = {account, hex(first)};
        service->setMembers({"alice", "bob", "carol"}, group);
        auto next = std::make_shared<unsigned long long>(first);
        auto ids = std::make_shared<std::mutex>();
        const Timestamp fixed = now;
        VoiceRoom::Timing timing;
        timing.connectTimeout = connectTimeout;
        model = std::make_unique<VoiceRoom>(
            test::testAccount(account), service, engine, timing, [fixed] { return fixed; },
            [next, ids] {
                std::lock_guard lock(*ids);
                return hex((*next)++);
            });
        if (joined) {
            model->join(group);
            EXPECT_EQ(model->state().joinedGroupId, std::optional<std::string>(group));
        }
    }

    void receive(const CallSignal& signal, const CallPeer& from,
                 std::optional<Timestamp> sentAt = std::nullopt) {
        GroupMessage message;
        message.id = "event-" + std::to_string(nextEvent_++);
        message.senderId = from.accountId;
        message.kind = signal.kind();
        message.content = signal.content(from.sessionId);
        message.sentAt = sentAt.value_or(now);
        service->pushEvent(GroupEvent{me.accountId, group, message});
    }

    // The first event of a kind this device sent, once it has sent one.
    std::optional<ParsedCallSignal> sent(std::uint64_t kind) {
        std::optional<ParsedCallSignal> found;
        eventually([&] {
            for (const auto& event : service->sentEvents())
                if (event.kind == kind) {
                    found = CallSignal::parse(event.kind, event.content);
                    return true;
                }
            return false;
        });
        return found;
    }

    std::vector<std::string> sentContents(std::uint64_t kind) {
        std::vector<std::string> contents;
        for (const auto& event : service->sentEvents())
            if (event.kind == kind) contents.push_back(event.content);
        return contents;
    }

    // The engine's name for the link this device offered to another, once it has.
    std::optional<std::string> engineLink(const CallPeer& peer) {
        std::optional<std::string> found;
        eventually([&] {
            for (const auto& event : service->sentEvents()) {
                auto parsed = CallSignal::parse(event.kind, event.content);
                if (parsed && parsed->signal.type == CallSignal::Type::offer &&
                    parsed->signal.to == peer && parsed->signal.sdp.rfind("offer:", 0) == 0) {
                    found = parsed->signal.sdp.substr(6);
                    return true;
                }
            }
            return false;
        });
        return found;
    }

    std::vector<std::optional<CallLinkState>> links() {
        std::vector<std::optional<CallLinkState>> states;
        for (const auto& participant : model->state().participants)
            states.push_back(participant.link);
        return states;
    }

    std::vector<CallPeer> participants() {
        std::vector<CallPeer> peers;
        for (const auto& participant : model->state().participants)
            peers.push_back(participant.id);
        return peers;
    }

    std::vector<CallPeer> seen() {
        std::vector<CallPeer> peers;
        auto state = model->state();
        if (auto found = state.seen.find(group); found != state.seen.end())
            for (const auto& participant : found->second) peers.push_back(participant.id);
        return peers;
    }

    // Lets everything already delivered be handled, before a test claims nothing happened.
    static void settle() { std::this_thread::sleep_for(40ms); }

    const Timestamp now = 1'800'000'000;
    std::shared_ptr<test::FakeChatService> service = std::make_shared<test::FakeChatService>();
    std::shared_ptr<test::FakeCallEngine> engine = std::make_shared<test::FakeCallEngine>();
    std::unique_ptr<VoiceRoom> model;
    CallPeer me;

private:
    int nextEvent_ = 0;
};

using States = std::vector<std::optional<CallLinkState>>;

TEST(VoiceRoom, aDeviceInTheRoomOffersToTheOneThatJoins) {
    Room room;
    ASSERT_EQ(room.service->sentEvents().size(), 1u);
    EXPECT_EQ(room.service->sentEvents().front().kind, CallSignal::joinKind);
    EXPECT_EQ(room.engine->startCount(), 1);

    room.receive(CallSignal::join(), bob);
    auto offer = room.sent(CallSignal::offerKind);
    ASSERT_TRUE(offer);
    EXPECT_EQ(offer->signal.to, bob);
    EXPECT_EQ(offer->session, room.me.sessionId);
    ASSERT_EQ(room.engine->offered().size(), 1u);
    const std::string engineLink = room.engine->offered().front();
    EXPECT_EQ(offer->signal.sdp, "offer:" + engineLink);
    EXPECT_EQ(room.links(), States{CallLinkState::connecting});
    EXPECT_EQ(room.model->state().participants.front().name, std::optional<std::string>("Bob"));

    room.receive(CallSignal::answer(room.me, offer->signal.link, "bob's answer"), bob);
    EXPECT_TRUE(eventually([&] { return room.engine->accepted().size() == 1; }));
    EXPECT_EQ(room.engine->accepted().front(), std::make_pair(engineLink, std::string("bob's answer")));

    room.engine->report(CallLinkState::connected, engineLink);
    EXPECT_TRUE(eventually([&] { return room.links() == States{CallLinkState::connected}; }));
}

TEST(VoiceRoom, theDeviceThatJoinsAnswersAnOffer) {
    Room room;
    room.receive(CallSignal::offer(room.me, "00000000000000f1", "bob's offer"), bob);
    auto answer = room.sent(CallSignal::answerKind);
    ASSERT_TRUE(answer);
    ASSERT_EQ(room.engine->answered().size(), 1u);
    const auto [engineLink, offer] = room.engine->answered().front();
    EXPECT_EQ(answer->signal, CallSignal::answer(bob, "00000000000000f1", "answer:" + engineLink));
    EXPECT_EQ(offer, "bob's offer");
    EXPECT_TRUE(room.engine->offered().empty());

    // A relay may deliver the same event twice.
    room.receive(CallSignal::offer(room.me, "00000000000000f1", "bob's offer"), bob);
    Room::settle();
    EXPECT_EQ(room.engine->answered().size(), 1u);
}

TEST(VoiceRoom, whenBothOfferTheLowerDevicesOfferStands) {
    // Alice ranks below Bob: her offer stands and his is dropped.
    Room alice;
    alice.receive(CallSignal::join(), bob);
    auto offer = alice.sent(CallSignal::offerKind);
    ASSERT_TRUE(offer);
    alice.receive(CallSignal::offer(alice.me, "00000000000000f1", "bob's offer"), bob);
    Room::settle();
    EXPECT_TRUE(alice.engine->answered().empty());
    EXPECT_TRUE(alice.engine->closed().empty());
    alice.receive(CallSignal::answer(alice.me, offer->signal.link, "bob's answer"), bob);
    EXPECT_TRUE(eventually([&] { return alice.engine->accepted().size() == 1; }));

    // Carol ranks above Bob: she drops her own offer and answers his.
    Room carolRoom("carol");
    carolRoom.receive(CallSignal::join(), bob);
    auto own = carolRoom.sent(CallSignal::offerKind);
    ASSERT_TRUE(own);
    ASSERT_TRUE(eventually([&] { return carolRoom.engine->offered().size() == 1; }));
    const std::string dropped = carolRoom.engine->offered().front();
    carolRoom.receive(CallSignal::offer(carolRoom.me, "00000000000000f2", "bob's offer"), bob);
    auto answer = carolRoom.sent(CallSignal::answerKind);
    ASSERT_TRUE(answer);
    EXPECT_EQ(answer->signal.to, bob);
    EXPECT_EQ(answer->signal.link, "00000000000000f2");
    EXPECT_TRUE(eventually([&] { return carolRoom.engine->closed() == std::vector{dropped}; }));
    EXPECT_EQ(carolRoom.participants().size(), 1u);

    // Bob's answer to the offer Carol dropped changes nothing.
    carolRoom.receive(CallSignal::answer(carolRoom.me, own->signal.link, "late"), bob);
    Room::settle();
    EXPECT_TRUE(carolRoom.engine->accepted().empty());
}

TEST(VoiceRoom, staleEventsStartNothing) {
    Room room;
    room.receive(CallSignal::join(), bob, room.now - 2 * 3600);
    room.receive(CallSignal::join(), carol, room.now + 2 * 3600);
    room.receive(CallSignal::offer(room.me, "00000000000000f1", "old"), bob, room.now - 61);
    Room::settle();
    EXPECT_TRUE(room.engine->offered().empty());
    EXPECT_TRUE(room.engine->answered().empty());
    EXPECT_TRUE(room.participants().empty());

    // A device that was offline hears hours later that a room was joined.
    Room outside("alice", false);
    outside.receive(CallSignal::join(), bob, outside.now - 2 * 3600);
    Room::settle();
    EXPECT_TRUE(outside.model->state().seen.empty());

    room.receive(CallSignal::join(), bob, room.now - 59);
    EXPECT_TRUE(eventually([&] { return room.engine->offered().size() == 1; }));
}

TEST(VoiceRoom, aDeviceThatLeavesIsDroppedAndItsLateJoinIgnored) {
    Room room;
    room.receive(CallSignal::join(), bob);
    ASSERT_TRUE(eventually([&] { return room.engine->offered().size() == 1; }));
    const std::string engineLink = room.engine->offered().front();

    room.receive(CallSignal::leave(), bob);
    EXPECT_TRUE(eventually([&] { return room.engine->closed() == std::vector{engineLink}; }));
    EXPECT_TRUE(room.participants().empty());

    // Relays keep no order: the join may arrive after the leave.
    room.receive(CallSignal::join(), bob);
    Room::settle();
    EXPECT_EQ(room.engine->offered().size(), 1u);

    // The same account joining again does so as a new session.
    room.receive(CallSignal::join(), CallPeer{"bob", "00000000000000b1"});
    EXPECT_TRUE(eventually([&] { return room.engine->offered().size() == 2; }));
}

TEST(VoiceRoom, eventsFromOutsideTheGroupAreIgnored) {
    Room room;
    const CallPeer mallory{"mallory", "00000000000000e0"};
    room.receive(CallSignal::join(), mallory);
    room.receive(CallSignal::offer(room.me, "00000000000000f1", "mallory's offer"), mallory);
    Room::settle();
    EXPECT_TRUE(room.engine->offered().empty());
    EXPECT_TRUE(room.engine->answered().empty());
    EXPECT_TRUE(room.participants().empty());

    Room outside("alice", false);
    outside.receive(CallSignal::join(), mallory);
    Room::settle();
    EXPECT_TRUE(outside.model->state().seen.empty());
}

TEST(VoiceRoom, aMemberRemovedFromTheGroupLosesItsLink) {
    Room room;
    room.receive(CallSignal::join(), bob);
    room.receive(CallSignal::join(), carol);
    ASSERT_TRUE(eventually([&] { return room.engine->offered().size() == 2; }));
    EXPECT_EQ(room.participants(), (std::vector<CallPeer>{bob, carol}));

    room.service->setMembers({"alice", "carol"}, group);
    room.service->pushEvent(GroupEvent{"alice", group, GroupStateChanged{}});
    EXPECT_TRUE(eventually([&] { return room.participants() == std::vector<CallPeer>{carol}; }));
    EXPECT_TRUE(eventually([&] { return room.engine->closed().size() == 1; }));

    // Removed itself, the device ends its call and sends nothing more to the group.
    room.service->setMembers({"carol"}, group);
    room.service->pushEvent(GroupEvent{"alice", group, GroupStateChanged{}});
    EXPECT_TRUE(eventually([&] { return !room.model->state().joinedGroupId; }));
    EXPECT_EQ(room.engine->stopCount(), 1);
    EXPECT_TRUE(room.sentContents(CallSignal::leaveKind).empty());
}

TEST(VoiceRoom, twoDevicesOfOneAccountLinkLikeAnyTwoDevices) {
    Room room;
    // Marmot handing the device its own join back starts nothing.
    room.receive(CallSignal::join(), room.me);
    Room::settle();
    EXPECT_TRUE(room.engine->offered().empty());

    const CallPeer phone{"alice", "00000000000000a9"};
    room.receive(CallSignal::join(), phone);
    auto offer = room.sent(CallSignal::offerKind);
    ASSERT_TRUE(offer);
    EXPECT_EQ(offer->signal.to, phone);
    ASSERT_EQ(room.model->state().participants.size(), 1u);
    EXPECT_TRUE(room.model->state().participants.front().isOwnAccount);

    // An offer for the phone is not this device's to answer.
    room.receive(CallSignal::offer(phone, "00000000000000f1", "for the phone"), bob);
    Room::settle();
    EXPECT_TRUE(room.engine->answered().empty());
}

TEST(VoiceRoom, anAnswerCountsOnlyFromTheDeviceThatWasOffered) {
    Room room;
    room.receive(CallSignal::join(), bob);
    auto offer = room.sent(CallSignal::offerKind);
    ASSERT_TRUE(offer);
    const std::string link = offer->signal.link;

    room.receive(CallSignal::answer(room.me, link, "carol's answer"), carol);
    room.receive(CallSignal::answer(room.me, link, "another session"),
                 CallPeer{"bob", "00000000000000b7"});
    Room::settle();
    EXPECT_TRUE(room.engine->accepted().empty());

    room.receive(CallSignal::answer(room.me, link, "bob's answer"), bob);
    EXPECT_TRUE(eventually([&] {
        const auto accepted = room.engine->accepted();
        return accepted.size() == 1 && accepted.front().second == "bob's answer";
    }));
}

TEST(VoiceRoom, anyFreshEventShowsItsSenderIsInTheRoom) {
    // Bob's join never arrived, his answer to Carol did.
    Room room;
    room.receive(CallSignal::answer(carol, "00000000000000f1", "for carol"), bob);
    auto offer = room.sent(CallSignal::offerKind);
    ASSERT_TRUE(offer);
    EXPECT_EQ(offer->signal.to, bob);
    EXPECT_TRUE(room.engine->accepted().empty());
}

TEST(VoiceRoom, aLinkThatDoesNotConnectInTimeFails) {
    Room room("alice", true, 30ms);
    room.receive(CallSignal::join(), bob);
    EXPECT_TRUE(eventually([&] { return room.links() == States{CallLinkState::failed}; }));
    EXPECT_TRUE(eventually([&] { return room.engine->closed().size() == 1; }));

    // Bob offering anew replaces the failed link.
    room.receive(CallSignal::offer(room.me, "00000000000000f1", "again"), bob);
    ASSERT_TRUE(eventually([&] { return room.engine->answered().size() == 1; }));
    const std::string engineLink = room.engine->answered().front().first;
    room.engine->report(CallLinkState::connected, engineLink);
    EXPECT_TRUE(eventually([&] { return room.links() == States{CallLinkState::connected}; }));
    std::this_thread::sleep_for(60ms);
    EXPECT_EQ(room.links(), States{CallLinkState::connected});
}

TEST(VoiceRoom, outsideTheRoomADeviceSeesWhoJoinsAndLeaves) {
    Room room("alice", false);
    room.receive(CallSignal::join(), bob);
    EXPECT_TRUE(eventually([&] { return room.seen() == std::vector<CallPeer>{bob}; }));
    const auto seen = room.model->state().seen.at(group).front();
    EXPECT_EQ(seen.name, std::optional<std::string>("Bob"));
    EXPECT_FALSE(seen.link.has_value());
    EXPECT_TRUE(room.engine->offered().empty());
    EXPECT_TRUE(room.service->sentEvents().empty());

    room.receive(CallSignal::leave(), bob);
    EXPECT_TRUE(eventually([&] { return room.model->state().seen.empty(); }));
}

TEST(VoiceRoom, leavingSaysSoAndReleasesTheEngine) {
    Room room;
    room.receive(CallSignal::join(), bob);
    ASSERT_TRUE(eventually([&] { return room.engine->offered().size() == 1; }));
    room.engine->report(CallLinkState::connected, room.engine->offered().front());
    EXPECT_TRUE(eventually([&] { return room.links() == States{CallLinkState::connected}; }));

    room.model->setMuted(true);
    EXPECT_TRUE(room.model->state().isMuted);
    EXPECT_TRUE(room.engine->isMuted());

    room.model->leave();
    EXPECT_FALSE(room.model->state().joinedGroupId);
    EXPECT_TRUE(room.participants().empty());
    EXPECT_FALSE(room.model->state().isMuted);
    EXPECT_EQ(room.engine->stopCount(), 1);
    auto leave = room.sent(CallSignal::leaveKind);
    ASSERT_TRUE(leave);
    EXPECT_EQ(leave->session, room.me.sessionId);
    // Whoever was connected is still in the room after this device left it.
    EXPECT_EQ(room.seen(), std::vector<CallPeer>{bob});

    // Joining again is a new session.
    room.model->join(group);
    const auto joins = room.sentContents(CallSignal::joinKind);
    ASSERT_EQ(joins.size(), 2u);
    EXPECT_NE(joins.front(), joins.back());
}

TEST(VoiceRoom, withoutTheMicrophoneNobodyJoins) {
    Room room("alice", false);
    room.engine->setStartFailure(Error(Error::Code::microphoneUnavailable, "no device"));
    try {
        room.model->join(group);
        FAIL() << "joined without a microphone";
    } catch (const Error& error) {
        EXPECT_EQ(error.code(), Error::Code::microphoneUnavailable);
    }
    EXPECT_FALSE(room.model->state().joinedGroupId);
    EXPECT_FALSE(room.model->state().isJoining);
    EXPECT_TRUE(room.service->sentEvents().empty());
}

TEST(VoiceRoom, aJoinThatCannotBeSentLeavesTheRoom) {
    Room room("alice", false);
    room.service->setSendFailure(Error(Error::Code::other, "offline"));
    EXPECT_THROW(room.model->join(group), Error);
    EXPECT_FALSE(room.model->state().joinedGroupId);
    EXPECT_FALSE(room.model->state().isJoining);
    EXPECT_EQ(room.engine->startCount(), 1);
    EXPECT_EQ(room.engine->stopCount(), 1);
}

TEST(VoiceRoom, everyChangeReachesTheRoomsReaders) {
    Room room("alice", false);
    std::mutex mutex;
    std::vector<VoiceRoom::State> states;
    auto changes = room.model->changes([&](const VoiceRoom::State& state) {
        std::lock_guard lock(mutex);
        states.push_back(state);
    });
    room.model->join(group);
    std::lock_guard lock(mutex);
    ASSERT_GE(states.size(), 2u);
    EXPECT_TRUE(states.front().isJoining);
    EXPECT_EQ(states.back().joinedGroupId, std::optional<std::string>(group));
    EXPECT_FALSE(states.back().isJoining);
}

TEST(VoiceRoom, theRoomLeavesWhenItGoesAway) {
    Room room;
    room.model.reset();
    EXPECT_EQ(room.sentContents(CallSignal::leaveKind).size(), 1u);
    EXPECT_EQ(room.engine->stopCount(), 1);
    EXPECT_EQ(room.service->openEventFeeds(), 0);
    EXPECT_EQ(room.engine->openFeeds(), 0);
}

TEST(CallSignal, signalsSurviveTheirWireFormat) {
    const std::vector<CallSignal> signals{
        CallSignal::join(), CallSignal::leave(),
        CallSignal::offer(bob, "00000000000000f1", "v=0\r\na=x\r\n"),
        CallSignal::answer(carol, "00000000000000f2", "v=0\r\n"),
    };
    for (const auto& signal : signals) {
        auto parsed = CallSignal::parse(signal.kind(), signal.content("00000000000000a0"));
        ASSERT_TRUE(parsed);
        EXPECT_EQ(parsed->session, "00000000000000a0");
        EXPECT_EQ(parsed->signal, signal);
    }
    EXPECT_EQ(CallSignal::join().content("00000000000000a0"),
              R"({"session":"00000000000000a0","v":1})");
    EXPECT_EQ(CallSignal::offer(bob, "00000000000000f1", "v=0\r\n").content("00000000000000a0"),
              R"({"link":"00000000000000f1","sdp":"v=0\r\n","session":"00000000000000a0",)"
              R"("to":{"account":"bob","session":"00000000000000b0"},"v":1})");
    EXPECT_TRUE(CallSignal::isId(CallSignal::randomId()));
    EXPECT_NE(CallSignal::randomId(), CallSignal::randomId());

    const auto join = CallSignal::joinKind;
    EXPECT_FALSE(CallSignal::parse(9, R"({"session":"00000000000000a0","v":1})"));
    EXPECT_FALSE(CallSignal::parse(join, R"({"session":"00000000000000a0","v":2})"));
    EXPECT_FALSE(CallSignal::parse(join, R"({"session":"00000000000000A0","v":1})"));
    EXPECT_FALSE(CallSignal::parse(join, R"({"session":"a0","v":1})"));
    EXPECT_FALSE(CallSignal::parse(join, "not json"));
    EXPECT_FALSE(CallSignal::parse(CallSignal::offerKind, R"({"session":"00000000000000a0","v":1})"));
    EXPECT_LT((CallPeer{"a", "f"}), (CallPeer{"b", "0"}));
    EXPECT_LT((CallPeer{"a", "0"}), (CallPeer{"a", "f"}));
}

// What another platform's encoder may write: other key orders, spaces, escapes and fields this
// build does not know.
TEST(CallSignal, anyValidJsonOfTheRightShapeIsRead) {
    auto parsed = CallSignal::parse(
        CallSignal::answerKind,
        "{ \"v\" : 1, \"extra\": [1, {\"x\": null}], \"to\": {\"session\": \"00000000000000b0\", "
        "\"account\": \"bob\"}, \"session\": \"00000000000000a0\", \"link\": "
        "\"00000000000000f1\", \"sdp\": \"v=0\\r\\na=\\u0041\\/\\\"\" }");
    ASSERT_TRUE(parsed);
    EXPECT_EQ(parsed->signal, CallSignal::answer(bob, "00000000000000f1", "v=0\r\na=A/\""));
    const auto join = CallSignal::joinKind;
    EXPECT_TRUE(CallSignal::parse(join, R"({"session":"00000000000000a0","v":1,"to":null})"));
    EXPECT_FALSE(CallSignal::parse(join, R"({"session":"00000000000000a0","v":1,"link":5})"));
    EXPECT_FALSE(CallSignal::parse(join, R"({"session":"00000000000000a0","v":"1"})"));
    EXPECT_FALSE(CallSignal::parse(join, R"({"session":"00000000000000a0","v":1} x)"));
    EXPECT_FALSE(CallSignal::parse(join, R"({"session":"00000000000000a0","v":01})"));
    EXPECT_FALSE(CallSignal::parse(join, "{\"session\":\"00000000000000a0\n\",\"v\":1}"));
    const std::string longSdp(CallSignal::maxDescriptionBytes + 1, 'x');
    EXPECT_FALSE(CallSignal::parse(CallSignal::offerKind,
                                   CallSignal::offer(bob, "00000000000000f1", longSdp)
                                       .content("00000000000000a0")));
    std::string deep = std::string(100, '[') + std::string(100, ']');
    EXPECT_FALSE(CallSignal::parse(join, R"({"session":"00000000000000a0","v":1,"x":)" + deep + "}"));
}

}  // namespace
}  // namespace kannu
