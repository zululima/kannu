#include <gtest/gtest.h>

#include "eventually.h"
#include "fake_chat_service.h"
#include "kannu/models/session_model.h"

namespace kannu::models {
namespace {

using test::eventually;
using test::FakeChatService;
using Phase = KannuEnums::Phase;

std::unique_ptr<SessionModel> session(std::shared_ptr<FakeChatService> service) {
    return std::make_unique<SessionModel>([service] { return service; },
                                          std::chrono::milliseconds(5));
}

bool loaded(SessionModel& model) {
    model.load();
    return eventually([&] { return model.phase() != Phase::Loading; });
}

TEST(SessionModel, aDeviceWithNoAccountShowsTheWelcomeScreen) {
    auto model = session(std::make_shared<FakeChatService>());
    ASSERT_TRUE(loaded(*model));
    EXPECT_EQ(model->phase(), Phase::Welcome);
}

TEST(SessionModel, aStorageRootAnotherProcessHoldsIsReported) {
    SessionModel model([]() -> std::shared_ptr<ChatService> {
        throw Error(Error::Code::storageBusy, "busy");
    });
    ASSERT_TRUE(loaded(model));
    EXPECT_EQ(model.phase(), Phase::Unavailable);
    EXPECT_EQ(model.unavailableError(), KannuEnums::ErrorCode::StorageBusy);
}

TEST(SessionModel, creatingAnAccountEntersTheChatsAndWatchesPublication) {
    auto service = std::make_shared<FakeChatService>();
    service->setSetupStates({AccountSetupState::localReady, AccountSetupState::publishing,
                             AccountSetupState::networkReady});
    auto model = session(service);
    ASSERT_TRUE(loaded(*model));
    model->createAccount();
    ASSERT_TRUE(eventually([&] { return model->phase() == Phase::Ready; }));
    EXPECT_EQ(model->accountId(), "created");
    EXPECT_TRUE(eventually(
        [&] { return model->pendingSetup() == KannuEnums::SetupState::Publishing; }));
    EXPECT_TRUE(
        eventually([&] { return model->pendingSetup() == KannuEnums::SetupState::None; }));
}

TEST(SessionModel, anExistingAccountOpensWithoutTheWelcomeScreen) {
    auto service = std::make_shared<FakeChatService>();
    service->setAccounts({test::testAccount("alice")});
    auto model = session(service);
    ASSERT_TRUE(loaded(*model));
    EXPECT_EQ(model->phase(), Phase::Ready);
    EXPECT_EQ(model->accountId(), "alice");
}

TEST(SessionModel, anUnfinishedSignInResumesAfterARestart) {
    auto service = std::make_shared<FakeChatService>();
    service->setAccounts({test::testAccount("imported")});
    service->setPending(test::testSignIn());
    auto model = session(service);
    ASSERT_TRUE(loaded(*model));
    EXPECT_EQ(model->phase(), Phase::SigningIn);
    EXPECT_NE(model->signIn(), nullptr);
}

TEST(SessionModel, aBadSecretKeyStaysOnTheWelcomeScreenWithAnError) {
    auto model = session(std::make_shared<FakeChatService>());
    ASSERT_TRUE(loaded(*model));
    model->signInWithKey("npub1abc");
    ASSERT_TRUE(eventually([&] { return model->error() != KannuEnums::ErrorCode::None; }));
    EXPECT_EQ(model->error(), KannuEnums::ErrorCode::InvalidSecretKey);
    EXPECT_EQ(model->phase(), Phase::Welcome);
    model->clearError();
    EXPECT_EQ(model->error(), KannuEnums::ErrorCode::None);
}

TEST(SessionModel, aFinishedSignInEntersTheChats) {
    auto service = std::make_shared<FakeChatService>();
    service->setSignInResults({test::testSignIn(1), test::testSignIn(2, true)});
    auto model = session(service);
    ASSERT_TRUE(loaded(*model));
    model->signInWithKey("nsec1abc");
    ASSERT_TRUE(eventually([&] { return model->phase() == Phase::SigningIn; }));
    service->setAccounts({test::testAccount("imported")});
    model->signIn()->run();
    EXPECT_TRUE(eventually([&] { return model->phase() == Phase::Ready; }));
    EXPECT_EQ(model->accountId(), "imported");
}

TEST(SessionModel, makesTheOtherScreensOnlyOnceSignedIn) {
    auto service = std::make_shared<FakeChatService>();
    auto model = session(service);
    EXPECT_EQ(model->chatList(), nullptr);
    service->setAccounts({test::testAccount("alice")});
    ASSERT_TRUE(loaded(*model));
    EXPECT_NE(model->chatList(), nullptr);
    EXPECT_NE(model->newGroup(), nullptr);
    EXPECT_NE(model->invite("g1"), nullptr);
    QPointer<ConversationModel> first = model->conversation("g1");
    ASSERT_TRUE(first);
    EXPECT_EQ(first->parent(), model.get());
    EXPECT_EQ(model->conversation(""), nullptr);

    QPointer<ConversationModel> second = model->conversation("g2");
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    EXPECT_FALSE(first);
    EXPECT_TRUE(second);
}

TEST(SessionModel, comingBackToTheFrontTellsMarmotTheNetworkIsBack) {
    auto service = std::make_shared<FakeChatService>();
    auto model = session(service);
    ASSERT_TRUE(loaded(*model));
    model->becameActive();
    EXPECT_TRUE(eventually([&] { return service->restoredConnectivity() == 1; }));
}

SignInProgress::Step noticeStep() {
    return {SignInProgress::StepKind::deviceNotice, SignInProgress::Status::needsInput,
            {SignInProgress::Action::continueAnyway}, {}};
}

TEST(SignInModel, theChecksStopAtTheDeviceNoticeAndGoOnAfterTheAnswer) {
    auto service = std::make_shared<FakeChatService>();
    service->setSignInResults({test::testSignIn(2, false, {noticeStep()}), test::testSignIn(3),
                               test::testSignIn(4, true)});
    SignInModel model(test::testSignIn(1), service);
    bool finished = false;
    QObject::connect(&model, &SignInModel::finished, [&] { finished = true; });
    model.run();
    ASSERT_TRUE(eventually([&] { return model.progress().revision == 2 && !model.isWorking(); }));
    EXPECT_TRUE(model.needsUser());
    EXPECT_TRUE(model.showsDeviceNotice());
    EXPECT_FALSE(finished);
    const QVariantMap step = model.steps().at(0).toMap();
    EXPECT_EQ(step["kind"].value<KannuEnums::SignInStep>(), KannuEnums::SignInStep::DeviceNotice);
    EXPECT_TRUE(step["needsAnswer"].toBool());
    model.performAction(KannuEnums::SignInAction::ContinueAnyway,
                        KannuEnums::SignInStep::DeviceNotice);
    ASSERT_TRUE(eventually([&] { return model.isReady(); }));
    EXPECT_EQ(service->commands(),
              (std::vector<SignInCommand>{{SignInCommand::Kind::acknowledgeDeviceNotice,
                                           SignInProgress::StepKind::deviceNotice}}));
    EXPECT_TRUE(finished);
}

TEST(SignInModel, anOlderUpdateDoesNotReplaceANewerOne) {
    auto service = std::make_shared<FakeChatService>();
    service->setSignInResults({test::testSignIn(5, false, {noticeStep()})});
    SignInModel model(test::testSignIn(1), service);
    model.run();
    ASSERT_TRUE(eventually([&] { return model.progress().revision == 5; }));
    ASSERT_TRUE(eventually([&] { return service->openSignInFeeds() == 1 && !model.isWorking(); }));
    service->pushSignIn(test::testSignIn(3));
    service->pushSignIn(test::testSignIn(6, false, {noticeStep()}));
    EXPECT_TRUE(eventually([&] { return model.progress().revision == 6; }));
}

TEST(SignInModel, aProposalShowsEachRelayAndWaitsForTheUser) {
    auto service = std::make_shared<FakeChatService>();
    SignInProgress proposed = test::testSignIn(2);
    proposed.proposal = SignInProgress::Proposal{SignInProgress::StepKind::inboxRelays,
                                                 {"wss://a", "wss://b"}, true};
    service->setSignInResults({proposed});
    SignInModel model(test::testSignIn(1), service);
    model.run();
    ASSERT_TRUE(eventually([&] { return model.hasProposal(); }));
    EXPECT_EQ(model.proposalStep(), KannuEnums::SignInStep::InboxRelays);
    EXPECT_EQ(model.proposalRelays(), (QStringList{"wss://a", "wss://b"}));
    EXPECT_TRUE(model.proposalIsInconclusive());
    EXPECT_TRUE(model.needsUser());
}

TEST(SignInModel, cancellingRemovesTheAccountAndEndsTheSignIn) {
    auto service = std::make_shared<FakeChatService>();
    SignInModel model(test::testSignIn(), service);
    bool finished = false;
    QObject::connect(&model, &SignInModel::finished, [&] { finished = true; });
    model.cancel();
    ASSERT_TRUE(eventually([&] { return finished; }));
    EXPECT_EQ(service->cancelledSignIns(), std::vector<std::string>{"imported"});
}

}  // namespace
}  // namespace kannu::models
