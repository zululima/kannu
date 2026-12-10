#include <gtest/gtest.h>

#include <QDateTime>

#include "eventually.h"
#include "fake_call_engine.h"
#include "fake_chat_service.h"
#include "kannu/models/session_model.h"
#include "kannu/models/voice_room_model.h"

namespace kannu::models {
namespace {

using test::eventually;
using test::FakeCallEngine;
using test::FakeChatService;

const char* const group = "group";

// An event of the group's voice room from another device, sent now.
void push(FakeChatService& service, const CallSignal& signal, const std::string& sender,
          const std::string& session) {
    GroupMessage message;
    message.id = sender + session + std::to_string(signal.kind());
    message.senderId = sender;
    message.kind = signal.kind();
    message.content = signal.content(session);
    message.sentAt = static_cast<Timestamp>(QDateTime::currentSecsSinceEpoch());
    service.pushEvent(GroupEvent{"alice", group, message});
}

struct Room {
    Room() { service->setMembers({"alice", "mia"}, group); }

    std::shared_ptr<FakeChatService> service = std::make_shared<FakeChatService>();
    std::shared_ptr<FakeCallEngine> engine = std::make_shared<FakeCallEngine>();
    VoiceRoomModel model{test::testAccount("alice"), service, engine};
};

TEST(VoiceRoomModel, joiningShowsWhoIsHereAndEachLink) {
    Room room;
    room.model.join(group);
    ASSERT_TRUE(eventually([&] { return room.model.joinedGroupId() == group; }));
    EXPECT_FALSE(room.model.isJoining());
    EXPECT_EQ(room.model.participants()->count(), 0);

    push(*room.service, CallSignal::join(), "mia", "00000000000000b0");
    ASSERT_TRUE(eventually([&] { return room.model.participants()->count() == 1; }));
    const QModelIndex mia = room.model.participants()->index(0);
    EXPECT_EQ(mia.data(ParticipantRows::Name).toString(), "Mia");
    EXPECT_FALSE(mia.data(ParticipantRows::IsOwnAccount).toBool());
    EXPECT_EQ(mia.data(ParticipantRows::Link).value<KannuEnums::LinkState>(),
              KannuEnums::LinkState::Connecting);

    ASSERT_TRUE(eventually([&] { return room.engine->offered().size() == 1; }));
    room.engine->report(CallLinkState::connected, room.engine->offered().front());
    EXPECT_TRUE(eventually([&] {
        return room.model.participants()->index(0).data(ParticipantRows::Link)
                   .value<KannuEnums::LinkState>() == KannuEnums::LinkState::Connected;
    }));

    room.model.setMuted(true);
    EXPECT_TRUE(eventually([&] { return room.model.isMuted(); }));
    EXPECT_TRUE(room.engine->isMuted());

    room.model.leave();
    ASSERT_TRUE(eventually([&] { return room.model.joinedGroupId().isEmpty(); }));
    EXPECT_EQ(room.model.participants()->count(), 0);
    EXPECT_FALSE(room.model.isMuted());
    // Mia was connected when this device left, so she is still listed as in the room.
    const QVariantList seen = room.model.seen().value(group).toList();
    ASSERT_EQ(seen.size(), 1);
    EXPECT_EQ(seen.front().toMap().value("name").toString(), "Mia");
}

TEST(VoiceRoomModel, outsideTheRoomItListsWhoWasSeen) {
    Room room;
    push(*room.service, CallSignal::join(), "alice", "00000000000000a9");
    ASSERT_TRUE(eventually([&] { return room.model.seen().contains(group); }));
    const QVariantMap seen = room.model.seen().value(group).toList().front().toMap();
    EXPECT_TRUE(seen.value("isOwnAccount").toBool());
    EXPECT_TRUE(room.engine->offered().empty());
}

TEST(VoiceRoomModel, withoutAMicrophoneTheErrorSaysSo) {
    Room room;
    room.engine->setStartFailure(Error(Error::Code::microphoneUnavailable, "no device"));
    room.model.join(group);
    ASSERT_TRUE(eventually(
        [&] { return room.model.error() == KannuEnums::ErrorCode::MicrophoneUnavailable; }));
    EXPECT_TRUE(room.model.joinedGroupId().isEmpty());
    EXPECT_FALSE(room.model.isJoining());
}

TEST(VoiceRoomModel, theRoomLeavesWhenTheModelGoes) {
    auto service = std::make_shared<FakeChatService>();
    service->setMembers({"alice", "mia"}, group);
    auto engine = std::make_shared<FakeCallEngine>();
    {
        VoiceRoomModel model(test::testAccount("alice"), service, engine);
        model.join(group);
        ASSERT_TRUE(eventually([&] { return model.joinedGroupId() == group; }));
    }
    EXPECT_TRUE(eventually([&] { return engine->stopCount() == 1; }));
    EXPECT_TRUE(eventually([&] { return service->openEventFeeds() == 0; }));
}

TEST(VoiceRoomModel, theSessionMakesOneOnlyWithAnEngine) {
    auto service = std::make_shared<FakeChatService>();
    service->setAccounts({test::testAccount("alice")});
    int engines = 0;
    SessionModel withEngine([service] { return service; }, std::chrono::milliseconds(5), [&] {
        ++engines;
        return std::make_shared<FakeCallEngine>();
    });
    withEngine.load();
    ASSERT_TRUE(eventually([&] { return withEngine.phase() == KannuEnums::Phase::Ready; }));
    ASSERT_NE(withEngine.voiceRoom(), nullptr);
    EXPECT_EQ(withEngine.voiceRoom()->parent(), &withEngine);
    EXPECT_EQ(engines, 1);

    SessionModel withoutEngine([service] { return service; }, std::chrono::milliseconds(5));
    withoutEngine.load();
    ASSERT_TRUE(eventually([&] { return withoutEngine.phase() == KannuEnums::Phase::Ready; }));
    EXPECT_EQ(withoutEngine.voiceRoom(), nullptr);
}

}  // namespace
}  // namespace kannu::models
