#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "fake_chat_service.h"
#include "kannu/voice_room.h"
#include "kannu/webrtc_call_engine.h"

// Real WebRTC, every engine in this one process, as WebRTCCallEngineTests.swift does it. The
// engines run without an audio device and offer only loopback addresses, so the tests open no
// microphone and send nothing to a network.
namespace kannu {
namespace {

using namespace std::chrono_literals;

WebRTCCallEngine::Options testOptions() {
    WebRTCCallEngine::Options options;
    options.stunServers = {};
    options.audio = WebRTCCallEngine::Options::Audio::silent;
    options.loopbackOnly = true;
    options.gatheringTimeout = 5s;
    return options;
}

bool until(const std::function<bool()>& condition, std::chrono::seconds limit = 20s) {
    const auto deadline = std::chrono::steady_clock::now() + limit;
    while (std::chrono::steady_clock::now() < deadline) {
        if (condition()) return true;
        std::this_thread::sleep_for(50ms);
    }
    return condition();
}

// Every state each link of an engine reported, in order.
class States {
public:
    explicit States(CallEngine& engine)
        : subscription_(engine.updates([this](const CallLinkUpdate& update) {
              std::lock_guard lock(mutex_);
              seen_[update.link].push_back(update.state);
          })) {}

    std::optional<CallLinkState> last(const std::string& link) {
        std::lock_guard lock(mutex_);
        auto& all = seen_[link];
        if (all.empty()) return std::nullopt;
        return all.back();
    }

    std::vector<CallLinkState> all(const std::string& link) {
        std::lock_guard lock(mutex_);
        return seen_[link];
    }

private:
    std::mutex mutex_;
    std::map<std::string, std::vector<CallLinkState>> seen_;
    std::unique_ptr<Subscription> subscription_;
};

std::uint64_t received(WebRTCCallEngine& engine, const std::string& link) {
    auto counters = engine.audioCounters(link);
    return counters ? counters->packetsReceived : 0;
}

std::vector<std::string> lines(const std::string& sdp, const std::string& prefix) {
    std::vector<std::string> found;
    std::istringstream stream(sdp);
    for (std::string line; std::getline(stream, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind(prefix, 0) == 0) found.push_back(line);
    }
    return found;
}

// The section of a description that starts at its m= line of that kind, to the next m= line.
std::string section(const std::string& sdp, const std::string& kind) {
    const auto start = sdp.find("m=" + kind);
    if (start == std::string::npos) return {};
    const auto end = sdp.find("\r\nm=", start);
    return sdp.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

std::vector<std::string> codecNames(const std::string& video) {
    std::vector<std::string> names;
    for (const auto& line : lines(video, "a=rtpmap:")) {
        const auto space = line.find(' ');
        names.push_back(line.substr(space + 1, line.find('/', space) - space - 1));
    }
    return names;
}

// Flips one hex digit of the certificate fingerprint in a description.
std::string withAnotherFingerprint(std::string sdp) {
    const std::string marker = "a=fingerprint:sha-256 ";
    const auto at = sdp.find(marker) + marker.size();
    sdp[at] = sdp[at] == '0' ? '1' : '0';
    return sdp;
}

// Which sound libraries this process has loaded, by its memory map.
std::set<std::string> soundLibraries() {
    std::set<std::string> found;
    std::ifstream maps("/proc/self/maps");
    for (std::string line; std::getline(maps, line);)
        for (const char* name : {"libpulse", "libasound", "libpipewire", "libjack"})
            if (line.find(name) != std::string::npos) found.insert(name);
    return found;
}

struct Linked {
    std::string offer;
    std::string answer;
};

// Links two started engines and waits until audio arrives at both ends.
Linked link(WebRTCCallEngine& offering, const std::string& offeringLink,
            WebRTCCallEngine& answering, const std::string& answeringLink) {
    Linked made;
    made.offer = offering.offer(offeringLink);
    made.answer = answering.answer(answeringLink, made.offer);
    offering.accept(made.answer, offeringLink);
    EXPECT_TRUE(until([&] { return received(offering, offeringLink) > 0; }));
    EXPECT_TRUE(until([&] { return received(answering, answeringLink) > 0; }));
    return made;
}

TEST(WebRTCCallEngine, twoEnginesConnectAndCarryAudio) {
    WebRTCCallEngine alice(testOptions());
    WebRTCCallEngine bob(testOptions());
    States aliceStates(alice);
    States bobStates(bob);
    alice.start();
    bob.start();

    const std::string offer = alice.offer("to-bob");
    EXPECT_NE(offer.find("m=audio"), std::string::npos);
    EXPECT_NE(offer.find("a=fingerprint:sha-256 "), std::string::npos);
    const auto candidates = lines(offer, "a=candidate:");
    EXPECT_FALSE(candidates.empty());
    for (const auto& candidate : candidates)
        EXPECT_TRUE(candidate.find(" 127.0.0.1 ") != std::string::npos ||
                    candidate.find(" ::1 ") != std::string::npos)
            << candidate;

    const std::string answer = bob.answer("to-alice", offer);
    EXPECT_NE(answer.find("a=fingerprint:sha-256 "), std::string::npos);
    alice.accept(answer, "to-bob");
    std::printf("[webrtc test] offer %zu bytes with %zu candidates, answer %zu bytes\n",
                offer.size(), candidates.size(), answer.size());

    EXPECT_TRUE(until([&] { return aliceStates.last("to-bob") == CallLinkState::connected; }));
    EXPECT_TRUE(until([&] { return bobStates.last("to-alice") == CallLinkState::connected; }));

    // Encrypted audio packets arriving at both ends: the link carries media.
    EXPECT_TRUE(until([&] { return received(alice, "to-bob") > 20; }));
    EXPECT_TRUE(until([&] { return received(bob, "to-alice") > 20; }));
    const auto atAlice = alice.audioCounters("to-bob").value_or(WebRTCCallEngine::AudioCounters{});
    const auto atBob = bob.audioCounters("to-alice").value_or(WebRTCCallEngine::AudioCounters{});
    std::printf("[webrtc test] audio packets: alice sent %llu received %llu, bob sent %llu "
                "received %llu\n",
                (unsigned long long)atAlice.packetsSent, (unsigned long long)atAlice.packetsReceived,
                (unsigned long long)atBob.packetsSent, (unsigned long long)atBob.packetsReceived);
    EXPECT_EQ(soundLibraries(), std::set<std::string>());

    EXPECT_EQ(alice.openLinks(), std::vector<std::string>{"to-bob"});
    alice.stop();
    bob.stop();
    EXPECT_TRUE(alice.openLinks().empty());
}

// What the design rests on: a device only links to the holder of the certificate whose
// fingerprint came in the description it was given. Alice gets a forged answer, then Bob a
// forged offer.
class ForgedFingerprint : public testing::TestWithParam<bool> {};

TEST_P(ForgedFingerprint, aLinkNeverConnectsToACertificateItsDescriptionDoesNotName) {
    const bool forgedAnswer = GetParam();
    WebRTCCallEngine alice(testOptions());
    WebRTCCallEngine bob(testOptions());
    States aliceStates(alice);
    States bobStates(bob);
    alice.start();
    bob.start();

    const std::string offer = alice.offer("to-bob");
    const std::string answer =
        bob.answer("to-alice", forgedAnswer ? offer : withAnotherFingerprint(offer));
    alice.accept(forgedAnswer ? withAnotherFingerprint(answer) : answer, "to-bob");

    WebRTCCallEngine& deceived = forgedAnswer ? alice : bob;
    States& deceivedStates = forgedAnswer ? aliceStates : bobStates;
    const std::string deceivedLink = forgedAnswer ? "to-bob" : "to-alice";
    WebRTCCallEngine& other = forgedAnswer ? bob : alice;
    States& otherStates = forgedAnswer ? bobStates : aliceStates;
    const std::string otherLink = forgedAnswer ? "to-alice" : "to-bob";

    const auto started = std::chrono::steady_clock::now();
    EXPECT_TRUE(until([&] { return deceivedStates.last(deceivedLink) == CallLinkState::failed; },
                      40s));
    const auto failedAfter = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - started);
    for (auto state : deceivedStates.all(deceivedLink)) EXPECT_NE(state, CallLinkState::connected);
    EXPECT_EQ(received(deceived, deceivedLink), 0u);
    // The other device checked a true description, so it may get as far as connected before
    // the refusal reaches it. It does not stay there and hears nothing.
    EXPECT_TRUE(until([&] { return otherStates.last(otherLink) != CallLinkState::connected; }, 40s));
    EXPECT_EQ(received(other, otherLink), 0u);
    std::printf("[webrtc test] forged %s: the deceived device's link failed after %lld ms\n",
                forgedAnswer ? "answer" : "offer", (long long)failedAfter.count());

    alice.stop();
    bob.stop();
}

INSTANTIATE_TEST_SUITE_P(WebRTCCallEngine, ForgedFingerprint, testing::Values(true, false),
                         [](const testing::TestParamInfo<bool>& info) {
                             return info.param ? "inTheAnswer" : "inTheOffer";
                         });

// The rules of src/docs/design.md for a share: every description carries the video section,
// open both ways, with the Mac's codecs. This device sends nothing on it, and the sound works.
TEST(WebRTCCallEngine, everyDescriptionCarriesTheVideoSectionOpenBothWays) {
    WebRTCCallEngine alice(testOptions());
    WebRTCCallEngine bob(testOptions());
    alice.start();
    bob.start();

    const auto [offer, answer] = link(alice, "to-bob", bob, "to-alice");
    for (const std::string& description : {offer, answer}) {
        EXPECT_LE(description.size(), CallSignal::maxDescriptionBytes);
        const std::string video = section(description, "video");
        ASSERT_FALSE(video.empty());
        EXPECT_NE(video.find("a=sendrecv"), std::string::npos);
        const auto codecs = codecNames(video);
        ASSERT_FALSE(codecs.empty());
        EXPECT_EQ(codecs.front(), "H264");
        EXPECT_NE(std::find(codecs.begin(), codecs.end(), "VP8"), codecs.end());
        for (const auto& codec : codecs)
            EXPECT_TRUE(std::set<std::string>({"H264", "VP8", "rtx", "red", "ulpfec"}).contains(codec))
                << codec;
        std::string named;
        for (const auto& codec : codecs) named += (named.empty() ? "" : " ") + codec;
        std::printf("[webrtc test] video codecs: %s\n", named.c_str());
    }
    std::printf("[webrtc test] with a video section: offer %zu bytes, answer %zu bytes\n",
                offer.size(), answer.size());
    EXPECT_TRUE(until([&] { return received(bob, "to-alice") > 20; }));
    EXPECT_TRUE(until([&] { return received(alice, "to-bob") > 20; }));

    alice.stop();
    bob.stop();
}

// No build has offered sound alone since the video section came, so this offer is a made one:
// Alice's own, cut short. Bob answers it without a video section.
TEST(WebRTCCallEngine, anOfferWithoutAVideoSectionIsAnsweredWithSoundAlone) {
    WebRTCCallEngine alice(testOptions());
    WebRTCCallEngine bob(testOptions());
    alice.start();
    bob.start();

    const std::string offer = alice.offer("to-bob");
    std::string audioOnly = offer.substr(0, offer.find("m=video"));
    const auto bundle = audioOnly.find("a=group:BUNDLE 0 1");
    ASSERT_NE(bundle, std::string::npos);
    audioOnly.replace(bundle, std::string("a=group:BUNDLE 0 1").size(), "a=group:BUNDLE 0");
    const std::string answer = bob.answer("to-alice", audioOnly);
    EXPECT_NE(answer.find("m=audio"), std::string::npos);
    EXPECT_EQ(answer.find("m=video"), std::string::npos);

    alice.stop();
    bob.stop();
}

TEST(WebRTCCallEngine, aCallWithoutStartOrAfterStopIsRefused) {
    WebRTCCallEngine alice(testOptions());
    EXPECT_THROW(alice.offer("to-bob"), Error);
    alice.start();
    alice.stop();
    EXPECT_THROW(alice.offer("to-bob"), Error);
    EXPECT_THROW(alice.accept("v=0\r\n", "to-bob"), Error);
}

// Three accounts, each with the room over a real engine, the group a table in memory. All join
// at the same moment, so offers cross, and every device still ends up linked to both others.
TEST(WebRTCCallEngine, threeDevicesFormAMesh) {
    auto hub = std::make_shared<test::FakeGroupHub>();
    const std::vector<std::string> names{"alice", "bob", "carol"};
    std::vector<std::unique_ptr<VoiceRoom>> rooms;
    for (const auto& name : names) {
        auto service = std::make_shared<test::FakeChatService>();
        service->setMembers(names, "group");
        service->setHub(hub);
        hub->add(service, name);
        rooms.push_back(std::make_unique<VoiceRoom>(test::testAccount(name), service,
                                                    std::make_shared<WebRTCCallEngine>(testOptions())));
    }

    std::vector<std::thread> joining;
    for (auto& room : rooms) joining.emplace_back([&room] { room->join("group"); });
    for (auto& thread : joining) thread.join();

    for (std::size_t i = 0; i < rooms.size(); ++i) {
        EXPECT_EQ(rooms[i]->state().joinedGroupId, std::optional<std::string>("group"));
        EXPECT_TRUE(until([&] {
            const auto state = rooms[i]->state();
            return state.participants.size() == 2 &&
                   state.participants[0].link == CallLinkState::connected &&
                   state.participants[1].link == CallLinkState::connected;
        })) << names[i];
        std::set<std::string> others;
        for (const auto& participant : rooms[i]->state().participants)
            others.insert(participant.id.accountId);
        std::set<std::string> expected(names.begin(), names.end());
        expected.erase(names[i]);
        EXPECT_EQ(others, expected);
    }

    rooms[2]->leave();
    EXPECT_TRUE(until([&] {
        return rooms[0]->state().participants.size() == 1 &&
               rooms[1]->state().participants.size() == 1;
    }));
    EXPECT_EQ(rooms[0]->state().participants.front().link, CallLinkState::connected);
}

}  // namespace
}  // namespace kannu
