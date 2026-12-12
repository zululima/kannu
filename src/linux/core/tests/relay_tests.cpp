#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <thread>

#include "kannu/kannu_client.h"
#include "kannu/voice_room.h"
#include "kannu/webrtc_call_engine.h"
#include "memory_secret_store.h"
#include "nsec.h"
#include "temporary_folder.h"

// Talks to the public relays in Configuration::defaultRelays(), so it runs only when
// KANNU_RELAY_TESTS=1 is in the environment. KANNU_TEST_RELAYS, a comma-separated list, tries
// other relays instead. Every key is made here, kept in memory and thrown away; the accounts
// publish only the default profile Marmot C makes for a new identity.
namespace kannu {

void PrintTo(const MemberOutcome& outcome, std::ostream* out) {
    static constexpr const char* names[] = {"added", "notReachable", "needsAppUpdate",
                                            "noInboxRelay", "lookupIncomplete"};
    *out << outcome.id.substr(0, 8) << " " << names[int(outcome.status)];
}

namespace {

using Clock = std::chrono::steady_clock;

std::vector<std::string> testRelays() {
    const char* list = std::getenv("KANNU_TEST_RELAYS");
    if (!list || !*list) return Configuration::defaultRelays();
    std::vector<std::string> relays;
    std::stringstream stream(list);
    for (std::string relay; std::getline(stream, relay, ',');)
        if (!relay.empty()) relays.push_back(relay);
    return relays;
}

Configuration configuration(const test::TemporaryFolder& folder, const std::string& name) {
    Configuration configuration = folder.configuration(name);
    configuration.relays = testRelays();
    configuration.inboxRelays = configuration.relays;
    configuration.discoveryRelays = configuration.relays;
    configuration.allowsLoopbackRelays = std::all_of(
        configuration.relays.begin(), configuration.relays.end(), Configuration::isOnThisDevice);
    return configuration;
}

class StageLog {
public:
    void stage(const std::string& text) const {
        const auto seconds =
            std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - start_).count();
        std::printf("[relay test +%llds] %s\n", static_cast<long long>(seconds), text.c_str());
        std::fflush(stdout);
    }

private:
    Clock::time_point start_ = Clock::now();
};

// The newest value a subscription delivered.
template <typename Value>
class Latest {
public:
    void set(Value value) {
        std::lock_guard lock(mutex_);
        value_ = std::move(value);
    }
    std::optional<Value> get() {
        std::lock_guard lock(mutex_);
        return value_;
    }

private:
    std::mutex mutex_;
    std::optional<Value> value_;
};

class Collected {
public:
    void add(const GroupEvent& event) {
        std::lock_guard lock(mutex_);
        events_.push_back(event);
    }
    std::vector<GroupEvent> values() {
        std::lock_guard lock(mutex_);
        return events_;
    }

private:
    std::mutex mutex_;
    std::vector<GroupEvent> events_;
};

struct TimedOut : std::runtime_error {
    explicit TimedOut(const std::string& stage)
        : std::runtime_error("timed out waiting until " + stage) {}
};

void waitUntil(const std::string& stage, const std::function<bool()>& condition,
               std::chrono::seconds limit = std::chrono::seconds(60)) {
    const auto deadline = Clock::now() + limit;
    while (!condition()) {
        if (Clock::now() > deadline) throw TimedOut(stage);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

std::string shortToken() {
    std::random_device device;
    char text[9];
    std::snprintf(text, sizeof text, "%08x", device());
    return text;
}

const std::string* textOf(const MessageContent& content) {
    return std::get_if<std::string>(&content);
}

void published(const StageLog& log, KannuClient& client, const Account& account,
               const std::string& name) {
    static constexpr const char* names[] = {"initializing", "localReady", "publishing",
                                            "networkReady", "recoveryRequired"};
    AccountSetupState last = AccountSetupState::initializing;
    try {
        waitUntil(name + "'s account is published", [&] {
            const AccountSetupState state = client.setupState(account);
            if (state != last) log.stage(name + "'s account is " + names[int(state)]);
            last = state;
            return state == AccountSetupState::networkReady;
        });
    } catch (const TimedOut&) {
        throw TimedOut(name + "'s account is published; it stayed " + names[int(last)]);
    }
}

// Both accounts join the group's voice room. The signalling goes through the group over the
// relays; the engines run without an audio device and link over loopback, as both are in this
// process.
void voiceRoom(KannuClient& alice, KannuClient& bob, const Account& aliceAccount,
               const Account& bobAccount, const std::string& groupId, const StageLog& log) {
    Collected ownEvents;
    auto ownFeed = alice.groupEvents([&](const GroupEvent& event) { ownEvents.add(event); });

    WebRTCCallEngine::Options options;
    options.stunServers = {};
    options.audio = WebRTCCallEngine::Options::Audio::silent;
    options.loopbackOnly = true;
    auto aliceEngine = std::make_shared<WebRTCCallEngine>(options);
    auto bobEngine = std::make_shared<WebRTCCallEngine>(options);
    // The rooms follow the clients' event streams, which KannuClient shares; they hold no
    // ownership of the clients.
    std::shared_ptr<ChatService> aliceService(&alice, [](ChatService*) {});
    std::shared_ptr<ChatService> bobService(&bob, [](ChatService*) {});
    VoiceRoom aliceRoom(aliceAccount, aliceService, aliceEngine);
    VoiceRoom bobRoom(bobAccount, bobService, bobEngine);
    aliceRoom.setLog([&](const std::string& line) { log.stage("Alice's room: " + line); });
    bobRoom.setLog([&](const std::string& line) { log.stage("Bob's room: " + line); });

    aliceRoom.join(groupId);
    EXPECT_EQ(aliceRoom.state().joinedGroupId, std::optional<std::string>(groupId));
    waitUntil("Bob's device sees Alice in the voice room", [&] {
        const auto seen = bobRoom.state().seen;
        auto found = seen.find(groupId);
        return found != seen.end() && found->second.size() == 1 &&
               found->second.front().id.accountId == aliceAccount.id;
    });
    log.stage("Alice joined the voice room and Bob's device saw it");

    bobRoom.join(groupId);
    EXPECT_EQ(bobRoom.state().joinedGroupId, std::optional<std::string>(groupId));
    log.stage("Bob joined the voice room");
    auto links = [](VoiceRoom& room) {
        std::vector<std::optional<CallLinkState>> states;
        for (const auto& participant : room.state().participants) states.push_back(participant.link);
        return states;
    };
    const std::vector<std::optional<CallLinkState>> connected{CallLinkState::connected};
    waitUntil("both devices report the link connected",
              [&] { return links(aliceRoom) == connected && links(bobRoom) == connected; });
    log.stage("offer and answer crossed the relays and both devices report the link connected");
    ASSERT_EQ(aliceRoom.state().participants.size(), 1u);
    ASSERT_EQ(bobRoom.state().participants.size(), 1u);
    EXPECT_EQ(aliceRoom.state().participants.front().id.accountId, bobAccount.id);
    EXPECT_EQ(bobRoom.state().participants.front().id.accountId, aliceAccount.id);
    EXPECT_FALSE(aliceRoom.state().participants.front().name.value_or("").empty());

    ASSERT_EQ(aliceEngine->openLinks().size(), 1u);
    ASSERT_EQ(bobEngine->openLinks().size(), 1u);
    const std::string aliceLink = aliceEngine->openLinks().front();
    const std::string bobLink = bobEngine->openLinks().front();
    auto received = [](WebRTCCallEngine& engine, const std::string& link) {
        auto counters = engine.audioCounters(link);
        return counters ? counters->packetsReceived : 0;
    };
    waitUntil("audio packets arrive at both devices", [&] {
        return received(*aliceEngine, aliceLink) > 20 && received(*bobEngine, bobLink) > 20;
    });
    log.stage("audio packets arrive at both devices");
    bool echoed = false;
    for (const auto& event : ownEvents.values()) {
        const auto* message = std::get_if<GroupMessage>(&event.payload);
        if (message && message->kind == CallSignal::joinKind &&
            message->senderId == aliceAccount.id)
            echoed = true;
    }
    log.stage(std::string("Marmot handed Alice's device its own join back: ") +
              (echoed ? "true" : "false"));

    bobRoom.leave();
    waitUntil("Alice's device sees Bob leave",
              [&] { return aliceRoom.state().participants.empty(); });
    log.stage("Bob left and Alice's device dropped the link");
    aliceRoom.leave();
}

bool reads(const std::optional<Conversation>& view, const std::string& text,
           const std::string& sender) {
    if (!view) return false;
    for (const auto& message : view->messages) {
        const auto* shown = textOf(message.content);
        if (shown && *shown == text && message.senderId == sender && !message.isOwn) return true;
    }
    return false;
}

TEST(RelayIntegration, twoAccountsChatInAGroup) {
    const char* enabled = std::getenv("KANNU_RELAY_TESTS");
    if (!enabled || std::string(enabled) != "1") GTEST_SKIP() << "set KANNU_RELAY_TESTS=1";

    test::TemporaryFolder folder;
    StageLog log;
    KannuClient alice(configuration(folder, "alice"), std::make_shared<test::MemorySecretStore>());
    KannuClient bob(configuration(folder, "bob"), std::make_shared<test::MemorySecretStore>());
    alice.setLog([&](const std::string& line) { log.stage("Alice's Marmot: " + line); });
    bob.setLog([&](const std::string& line) { log.stage("Bob's Marmot: " + line); });
    alice.start();
    bob.start();
    const Account aliceAccount = alice.createAccount();
    const Account bobAccount = bob.createAccount();
    log.stage("both accounts created on this device");

    published(log, alice, aliceAccount, "Alice");
    published(log, bob, bobAccount, "Bob");
    log.stage("both accounts published their relay lists and KeyPackage");

    Latest<std::vector<Chat>> bobChats;
    auto bobChatFeed = bob.chats(
        bobAccount, [&](std::vector<Chat> chats) { bobChats.set(std::move(chats)); },
        [&](const Error& error) {
            log.stage(std::string("Bob's chat list failed: ") + error.what());
        });
    Collected bobEvents;
    auto bobEventFeed = bob.groupEvents([&](const GroupEvent& event) { bobEvents.add(event); });

    const GroupCreation creation = alice.createGroup("Kannu relay test", {}, aliceAccount);
    ASSERT_TRUE(creation.groupId);
    const std::string groupId = *creation.groupId;
    const Member invitee = alice.resolveMember(bobAccount.npub);
    EXPECT_EQ(invitee.id, bobAccount.id);
    const auto outcomes = alice.invite({invitee}, groupId, aliceAccount);
    ASSERT_EQ(outcomes,
              (std::vector<MemberOutcome>{{bobAccount.id, MemberOutcome::Status::added}}));
    log.stage("Alice created the group and invited Bob by npub");

    auto bobHas = [&](bool invitation) {
        auto chats = bobChats.get();
        if (!chats) return false;
        for (const auto& chat : *chats)
            if (chat.id == groupId && chat.isInvitation == invitation) return true;
        return false;
    };
    waitUntil("Bob sees the invitation", [&] { return bobHas(true); });
    log.stage("Bob's chat list shows the invitation");
    bob.acceptInvitation(groupId, bobAccount);
    waitUntil("Bob's chat list shows the group as joined", [&] { return bobHas(false); });
    log.stage("Bob accepted");

    Latest<Conversation> aliceView;
    Latest<Conversation> bobView;
    auto aliceFeed = alice.conversation(
        groupId, aliceAccount, [&](Conversation next) { aliceView.set(std::move(next)); }, {});
    auto bobFeed = bob.conversation(
        groupId, bobAccount, [&](Conversation next) { bobView.set(std::move(next)); }, {});
    waitUntil("both may send", [&] {
        auto atAlice = aliceView.get();
        auto atBob = bobView.get();
        return atAlice && atAlice->canSend && atBob && atBob->canSend;
    });

    const std::string fromAlice = "Moi Bob " + shortToken();
    alice.sendText(fromAlice, groupId, aliceAccount);
    waitUntil("Bob reads Alice's message",
              [&] { return reads(bobView.get(), fromAlice, aliceAccount.id); });
    log.stage("Alice's text reached Bob");

    // Marmot orders a chat by whole seconds, and two messages of one second showed in either
    // order, so Bob's reply waits for the next second to be the newest.
    Timestamp aliceSentAt = 0;
    if (const auto received = bobView.get())
        for (const auto& message : received->messages)
            if (const auto* shown = textOf(message.content); shown && *shown == fromAlice)
                aliceSentAt = message.sentAt;
    while (static_cast<Timestamp>(std::time(nullptr)) <= aliceSentAt)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));

    const std::string fromBob = "Moi Alice " + shortToken();
    bob.sendText(fromBob, groupId, bobAccount);
    waitUntil("Alice reads Bob's message",
              [&] { return reads(aliceView.get(), fromBob, bobAccount.id); });
    log.stage("Bob's text reached Alice");

    waitUntil("Alice's own message is marked sent", [&] {
        auto view = aliceView.get();
        if (!view) return false;
        for (const auto& message : view->messages) {
            const auto* shown = textOf(message.content);
            if (shown && *shown == fromAlice && message.delivery == Delivery::sent) return true;
        }
        return false;
    });
    std::string lastPreview = "no chat list";
    try {
        waitUntil("Bob's chat list previews the newest message", [&] {
            auto chats = bobChats.get();
            if (!chats) return false;
            lastPreview = "no preview";
            for (const auto& chat : *chats) {
                if (chat.id != groupId || !chat.preview) continue;
                const auto* shown = textOf(chat.preview->content);
                lastPreview = (shown ? "\"" + *shown + "\"" : "not text") + " sent at " +
                              std::to_string(chat.preview->sentAt);
                return shown && *shown == fromBob;
            }
            return false;
        });
    } catch (const TimedOut&) {
        std::string times;
        if (auto view = bobView.get())
            for (const auto& message : view->messages)
                if (const auto* shown = textOf(message.content))
                    times += " \"" + *shown + "\" at " + std::to_string(message.sentAt) + ";";
        log.stage("Bob's chat list last previewed " + lastPreview + ". Bob's chat holds" + times);
        throw;
    }

    // What voice, screen sharing and the map will use: an app-defined event in the group.
    const std::uint64_t customKind = 4242;
    const std::string probe = "{\"probe\":true}";
    alice.sendGroupEvent(customKind, probe, {{"t", "kannu-test"}}, groupId, aliceAccount);
    waitUntil("Bob's event stream delivers the app-defined event", [&] {
        auto events = bobEvents.values();
        for (const auto& event : events) {
            const auto* message = std::get_if<GroupMessage>(&event.payload);
            if (event.groupId == groupId && message && message->kind == customKind &&
                message->content == probe && message->senderId == aliceAccount.id) {
                for (const auto& tag : message->tags)
                    if (tag == std::vector<std::string>{"t", "kannu-test"}) return true;
            }
        }
        return false;
    });
    log.stage("an app-defined event reached Bob's group event stream");
    bool chatInStream = false;
    for (const auto& event : bobEvents.values()) {
        const auto* message = std::get_if<GroupMessage>(&event.payload);
        if (message && message->kind == GroupMessage::chatKind && message->content == fromAlice)
            chatInStream = true;
    }
    EXPECT_TRUE(chatInStream);
    auto view = bobView.get();
    ASSERT_TRUE(view);
    for (const auto& message : view->messages) {
        const auto* shown = textOf(message.content);
        EXPECT_FALSE(shown && *shown == probe);
    }

    std::set<std::string> memberIds;
    for (const auto& member : bob.members(groupId, bobAccount)) memberIds.insert(member.id);
    EXPECT_EQ(memberIds, (std::set<std::string>{aliceAccount.id, bobAccount.id}));
    log.stage("Bob's device lists both accounts as members");

    voiceRoom(alice, bob, aliceAccount, bobAccount, groupId, log);
    view = bobView.get();
    ASSERT_TRUE(view);
    for (const auto& message : view->messages) {
        const auto* shown = textOf(message.content);
        EXPECT_FALSE(shown && shown->find("\"session\"") != std::string::npos);
    }

    aliceFeed.reset();
    bobFeed.reset();
    bobChatFeed.reset();
    bobEventFeed.reset();
    alice.close();
    bob.close();
}

std::string describe(const SignInProgress::Step& step, const SignInProgress& progress) {
    static constexpr const char* kinds[] = {"profile", "follows", "relays", "inboxRelays",
                                            "deviceNotice", "keyPackage"};
    static constexpr const char* statuses[] = {"pending", "checking", "passed",
                                               "needsInput", "failed", "skipped"};
    static constexpr const char* actions[] = {"retry", "continueWithout", "useRecommendedRelays",
                                              "continueAnyway"};
    static constexpr const char* problems[] = {"missing", "unreachable", "refused", "invalid",
                                               "other"};
    static constexpr const char* devices[] = {"noneFound", "possible", "unknown"};
    std::string text = std::string("stopped at ") + kinds[int(step.kind)] + " (" +
                       statuses[int(step.status)] + "), offered";
    for (auto action : step.actions) text += std::string(" ") + actions[int(action)];
    text += ", problems";
    for (auto problem : step.problems) text += std::string(" ") + problems[int(problem)];
    text += ", other devices ";
    text += progress.otherDevices ? devices[int(*progress.otherDevices)] : "none";
    return text;
}

TEST(RelayIntegration, anExistingKeySignsInAndACancelledSignInLeavesNothing) {
    const char* enabled = std::getenv("KANNU_RELAY_TESTS");
    if (!enabled || std::string(enabled) != "1") GTEST_SKIP() << "set KANNU_RELAY_TESTS=1";

    test::TemporaryFolder folder;
    StageLog log;

    // The "other device" makes the key and publishes it; the test reads the key from the
    // in-memory store that device was given.
    std::string secretKey;
    std::string madeId;
    {
        auto originStore = std::make_shared<test::MemorySecretStore>();
        KannuClient origin(configuration(folder, "origin"), originStore);
        origin.setLog([&](const std::string& line) { log.stage("origin's Marmot: " + line); });
        origin.start();
        const Account made = origin.createAccount();
        madeId = made.id;
        published(log, origin, made, "the origin");
        const auto hex = originStore->secretKeyHex(made.id);
        ASSERT_TRUE(hex);
        secretKey = test::nsec(*hex);
        origin.close();
    }
    log.stage("a throwaway key exists on the relays");

    {
        auto cancelledStore = std::make_shared<test::MemorySecretStore>();
        KannuClient cancelled(configuration(folder, "cancelled"), cancelledStore);
        cancelled.start();
        const SignInProgress begun = cancelled.beginSignIn(secretKey);
        EXPECT_EQ(begun.accountId, madeId);
        cancelled.cancelSignIn(begun.accountId);
        EXPECT_TRUE(cancelled.accounts().empty());
        EXPECT_EQ(cancelledStore->count(), 0u);
        cancelled.close();
    }
    log.stage("a cancelled sign-in left no account and no key");

    KannuClient client(configuration(folder, "second"), std::make_shared<test::MemorySecretStore>());
    client.setLog([&](const std::string& line) { log.stage("second device's Marmot: " + line); });
    client.start();
    SignInProgress progress = client.beginSignIn(secretKey);
    std::vector<SignInCommand> answers;
    for (int round = 0; round < 12 && !progress.isReady; ++round) {
        progress = client.continueSignIn(progress.accountId);
        if (progress.isReady) break;
        const SignInProgress::Step* stopped = nullptr;
        for (const auto& step : progress.steps)
            if (step.status == SignInProgress::Status::needsInput ||
                step.status == SignInProgress::Status::failed) {
                stopped = &step;
                break;
            }
        if (!stopped) continue;
        log.stage(describe(*stopped, progress));
        auto offers = [&](SignInProgress::Action action) {
            return std::find(stopped->actions.begin(), stopped->actions.end(), action) !=
                   stopped->actions.end();
        };
        SignInCommand answer;
        if (offers(SignInProgress::Action::continueAnyway))
            answer = {SignInCommand::Kind::acknowledgeDeviceNotice, stopped->kind};
        else if (offers(SignInProgress::Action::continueWithout))
            answer = {SignInCommand::Kind::continueWithout, stopped->kind};
        else if (offers(SignInProgress::Action::retry))
            answer = {SignInCommand::Kind::retry, stopped->kind};
        else {
            ADD_FAILURE() << "no action Kannu supports at this step";
            break;
        }
        answers.push_back(answer);
        progress = client.performSignIn(answer, progress);
    }
    EXPECT_TRUE(progress.isReady);
    EXPECT_NE(std::find(answers.begin(), answers.end(),
                        SignInCommand{SignInCommand::Kind::acknowledgeDeviceNotice,
                                      SignInProgress::StepKind::deviceNotice}),
              answers.end());
    std::vector<std::string> ids;
    for (const auto& account : client.accounts()) ids.push_back(account.id);
    EXPECT_EQ(ids, std::vector<std::string>{madeId});
    EXPECT_FALSE(client.pendingSignIn(madeId));
    log.stage("the key signed in on a second root after " + std::to_string(answers.size()) +
              " answers");
    client.close();
}

}  // namespace
}  // namespace kannu
