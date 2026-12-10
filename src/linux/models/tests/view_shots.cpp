// Renders each screen of the Linux app over the fake chat service with sample data and saves a
// PNG of it, so the views can be checked without a display, a keyring or the network:
//   kannu_view_shots <output folder>
#include <chrono>
#include <cstdio>
#include <functional>
#include <memory>

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QIcon>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickView>
#include <QQuickWindow>
#include <QThread>

#include "eventually.h"
#include "fake_call_engine.h"
#include "fake_chat_service.h"
#include "kannu/models/chat_list_model.h"
#include "kannu/models/group_models.h"
#include "kannu/models/session_model.h"
#include "kannu/models/sign_in_model.h"

Q_IMPORT_QML_PLUGIN(Kannu_ModelsPlugin)
Q_IMPORT_QML_PLUGIN(Kannu_ViewsPlugin)

namespace {

using namespace kannu;
using kannu::models::SessionModel;
using kannu::test::eventually;
using kannu::test::FakeChatService;
using Phase = KannuEnums::Phase;

// The npubs of NIP-19's own examples, and one more of the same length.
const char* const ownNpub = "npub10elfcs4fr0l0r8af98jlmgdh9c8tcxjvz9qkw038js35mp4dma8qzvjptg";
const char* const miaNpub = "npub180cvv07tjdrrgpa0j7j7tmnyl2yr6yr7l8j4s3evf6u64th6gkwsyjh6w6";
const char* const leoNpub = "npub1lez9x2fz0kq3ut8wv5h7ng6dyr4am2c9pl0e3js8tx5kw7fq4zdhsy6n2v";

Timestamp minutesAgo(int minutes) {
    return static_cast<Timestamp>(QDateTime::currentSecsSinceEpoch() - minutes * 60);
}

Account sam() {
    return {"5a3e", "5a3e", ownNpub, "Sam"};
}

ChatMessage text(const std::string& id, const std::string& sender, const std::string& body,
                 int minutes) {
    ChatMessage message;
    message.id = id;
    message.senderId = sender;
    message.senderName = sender;
    message.content = body;
    message.sentAt = minutesAgo(minutes);
    return message;
}

ChatMessage own(const std::string& id, const std::string& body, int minutes, Delivery delivery) {
    ChatMessage message = text(id, "5a3e", body, minutes);
    message.senderName = "Sam";
    message.isOwn = true;
    message.delivery = delivery;
    return message;
}

Conversation hiking() {
    Conversation conversation;
    conversation.title = {ChatTitle::Kind::named, "Hiking club", 4};
    conversation.memberCount = 4;
    conversation.canSend = true;
    conversation.canInvite = true;
    ChatMessage added = text("m1", "Mia", "", 300);
    added.content = SystemEvent{SystemEvent::Kind::memberAdded, "Mia", "Leo", std::nullopt};
    ChatMessage deleted = text("m5", "Leo", "", 40);
    deleted.content = DeletedMessage{};
    conversation.messages = {
        added,
        text("m2", "Mia", "Is everyone in for Saturday?", 90),
        own("m3", "Yes! Which trail?", 80, Delivery::sent),
        text("m4", "Leo",
             "The Nuuksio loop, about 11 km. Bring something warm: it was below zero there last "
             "weekend and the lake shore path is icy in the mornings.",
             60),
        deleted,
        text("m6", "Mia", "Saturday at 9 at the station?", 10),
        own("m7", "Works for me", 5, Delivery::pending),
        own("m8", "I can bring the thermos too", 2, Delivery::failed),
    };
    return conversation;
}

std::vector<Chat> chats() {
    Chat club;
    club.id = "hiking";
    club.title = {ChatTitle::Kind::named, "Hiking club", 4};
    club.preview = ChatPreview{"Mia", false, std::string("Saturday at 9 at the station?"),
                               minutesAgo(10)};
    club.unreadCount = 2;
    club.lastActivity = minutesAgo(10);

    Chat family;
    family.id = "family";
    family.title = {ChatTitle::Kind::named, "Family", 5};
    family.preview =
        ChatPreview{std::nullopt, true, std::string("I'll bring the cake."), minutesAgo(26 * 60)};
    family.lastActivity = minutesAgo(26 * 60);

    Chat unnamed;
    unnamed.id = "unnamed";
    unnamed.title = {ChatTitle::Kind::unnamedGroup, "", 3};
    unnamed.preview = ChatPreview{
        std::nullopt, false,
        SystemEvent{SystemEvent::Kind::memberAdded, "Leo", "Mia", std::nullopt},
        minutesAgo(4 * 24 * 60)};
    unnamed.lastActivity = minutesAgo(4 * 24 * 60);

    Chat books;
    books.id = "books";
    books.title = {ChatTitle::Kind::named, "Book circle", 6};
    books.isInvitation = true;
    books.lastActivity = minutesAgo(30);

    return {club, family, unnamed, books};
}

SignInProgress::Step step(SignInProgress::StepKind kind, SignInProgress::Status status,
                          std::vector<SignInProgress::Action> actions = {},
                          std::vector<SignInProgress::Problem> problems = {}) {
    return {kind, status, std::move(actions), std::move(problems)};
}

SignInProgress deviceNotice() {
    using K = SignInProgress::StepKind;
    using S = SignInProgress::Status;
    using A = SignInProgress::Action;
    SignInProgress progress;
    progress.accountId = "5a3e";
    progress.revision = 1;
    progress.steps = {
        step(K::profile, S::passed),
        step(K::follows, S::passed),
        step(K::relays, S::passed),
        step(K::inboxRelays, S::passed),
        step(K::deviceNotice, S::needsInput, {A::continueAnyway, A::retry}),
        step(K::keyPackage, S::pending),
    };
    progress.otherDevices = SignInProgress::OtherDevices::possible;
    return progress;
}

SignInProgress relayProposal() {
    using K = SignInProgress::StepKind;
    using S = SignInProgress::Status;
    using P = SignInProgress::Problem;
    SignInProgress progress;
    progress.accountId = "5a3e";
    progress.revision = 1;
    progress.steps = {
        step(K::profile, S::passed),
        step(K::follows, S::skipped),
        step(K::relays, S::needsInput, {}, {P::missing, P::unreachable}),
        step(K::inboxRelays, S::pending),
        step(K::deviceNotice, S::pending),
        step(K::keyPackage, S::pending),
    };
    progress.proposal = SignInProgress::Proposal{
        K::relays, {"wss://relay.primal.net", "wss://nos.lol", "wss://relay.damus.io"}, true};
    return progress;
}

void settle(int milliseconds = 400) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
}

std::unique_ptr<SessionModel> session(std::shared_ptr<FakeChatService> service, Phase until,
                                      std::shared_ptr<test::FakeCallEngine> engine = nullptr) {
    if (!engine) engine = std::make_shared<test::FakeCallEngine>();
    auto model = std::make_unique<SessionModel>([service] { return service; },
                                                std::chrono::milliseconds(50),
                                                [engine] { return engine; });
    model->load();
    if (!eventually([&] { return model->phase() == until; }))
        std::fprintf(stderr, "the session never reached phase %d\n", int(until));
    return model;
}

// A voice room event from another device of the group, sent now.
void voiceEvent(FakeChatService& service, const CallSignal& signal, const std::string& groupId,
                const std::string& sender, const std::string& session) {
    GroupMessage message;
    message.id = sender + session;
    message.senderId = sender;
    message.kind = signal.kind();
    message.content = signal.content(session);
    message.sentAt = minutesAgo(0);
    service.pushEvent(GroupEvent{sam().id, groupId, message});
}

// What the room calls its link to a device, from the offer it sent there.
std::string linkTo(FakeChatService& service, const std::string& session) {
    std::string link;
    eventually([&] {
        for (const auto& event : service.sentEvents()) {
            auto parsed = CallSignal::parse(event.kind, event.content);
            if (parsed && parsed->signal.type == CallSignal::Type::offer &&
                parsed->signal.to.sessionId == session) {
                link = parsed->signal.sdp.substr(std::string("offer:").size());
                return true;
            }
        }
        return false;
    });
    return link;
}

class Shots {
public:
    explicit Shots(QString folder) : folder_(std::move(folder)) {}

    int failures() const { return failures_; }

    // An ApplicationWindow, as Main is.
    void window(const QString& name, const QVariantMap& properties,
                const std::function<void(QQuickWindow&)>& prepare = {}) {
        QQmlComponent component(&engine_);
        component.loadFromModule("Kannu.Views", "Main");
        std::unique_ptr<QObject> object(component.createWithInitialProperties(properties));
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        if (!window) {
            std::fprintf(stderr, "%s: %s\n", qPrintable(name),
                         qPrintable(component.errorString()));
            ++failures_;
            return;
        }
        window->resize(960, 640);
        settle();
        if (prepare) prepare(*window);
        save(name, *window);
    }

    // A view that is not a window by itself, at the size its dialog gives it.
    void view(const QString& type, const QString& name, const QVariantMap& properties,
              QSize size) {
        QQuickView view(&engine_, nullptr);
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        view.setInitialProperties(properties);
        view.loadFromModule("Kannu.Views", type);
        if (view.status() != QQuickView::Ready) {
            for (const auto& error : view.errors())
                std::fprintf(stderr, "%s: %s\n", qPrintable(name), qPrintable(error.toString()));
            ++failures_;
            return;
        }
        view.resize(size);
        view.show();
        save(name, view);
    }

private:
    void save(const QString& name, QQuickWindow& window) {
        settle();
        const QString path = QDir(folder_).filePath(name + ".png");
        if (!window.grabWindow().save(path)) {
            std::fprintf(stderr, "%s: could not save %s\n", qPrintable(name), qPrintable(path));
            ++failures_;
            return;
        }
        std::printf("%s\n", qPrintable(path));
    }

    QString folder_;
    QQmlEngine engine_;
    int failures_ = 0;
};

QQuickItem* findView(QQuickWindow& window, const char* type) {
    for (auto* item : window.findChildren<QQuickItem*>())
        if (QString::fromLatin1(item->metaObject()->className()).startsWith(type)) return item;
    return nullptr;
}

void pick(QQuickWindow& window, const char* chatId) {
    if (auto* view = findView(window, "ChatsView"))
        view->setProperty("selectedChatId", chatId);
    else
        std::fprintf(stderr, "no ChatsView to pick a chat in\n");
    settle();
}

// The hiking club's chats with the voice room's sample devices: Mia and Leo, and Sam's phone.
struct VoiceSample {
    VoiceSample() {
        service->setAccounts({sam()});
        service->setChats(chats());
        service->setConversation("hiking", hiking());
        Conversation family{{ChatTitle::Kind::named, "Family", 5}, 5, {}, false, true, true};
        family.messages = {own("f1", "I'll bring the cake.", 26 * 60, Delivery::sent)};
        service->setConversation("family", family);
        for (const char* group : {"hiking", "family"})
            service->setMembers({"5a3e", "mia", "leo"}, group);
        model = session(service, Phase::Ready, engine);
    }

    std::shared_ptr<FakeChatService> service = std::make_shared<FakeChatService>();
    std::shared_ptr<test::FakeCallEngine> engine = std::make_shared<test::FakeCallEngine>();
    std::unique_ptr<SessionModel> model;
};

const char* const miaSession = "00000000000000b0";
const char* const leoSession = "00000000000000c0";
const char* const phoneSession = "00000000000000a9";

}  // namespace

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: kannu_view_shots <output folder>\n");
        return 2;
    }
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    // The offscreen platform loads no platform theme, so the style Plasma's would pick is set
    // here.
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"))
        QQuickStyle::setStyle("org.kde.desktop");
    QApplication app(argc, argv);
    if (QIcon::themeName().isEmpty() || QIcon::themeName() == "hicolor")
        QIcon::setThemeName("breeze");

    const QString folder = QString::fromLocal8Bit(argv[1]);
    QDir().mkpath(folder);
    Shots shots(folder);
    std::printf("style %s, icons %s\n", qPrintable(QQuickStyle::name()),
                qPrintable(QIcon::themeName()));

    {
        auto service = std::make_shared<FakeChatService>();
        auto model = session(service, Phase::Welcome);
        shots.window("welcome", {{"session", QVariant::fromValue(model.get())}});
        shots.view("WelcomeView", "welcome-key",
                   {{"session", QVariant::fromValue(model.get())}, {"showsSignIn", true}},
                   {960, 640});
    }
    for (const auto& [name, progress] :
         {std::pair{"sign-in", deviceNotice()}, std::pair{"sign-in-relays", relayProposal()}}) {
        auto service = std::make_shared<FakeChatService>();
        service->setPending(progress);
        service->setSignInResults({progress, progress});
        auto model = session(service, Phase::Welcome);
        model->signInWithKey("nsec1sample");
        eventually([&] { return model->phase() == Phase::SigningIn; });
        shots.window(name, {{"session", QVariant::fromValue(model.get())}});
    }
    {
        auto service = std::make_shared<FakeChatService>();
        service->setAccounts({sam()});
        service->setChats(chats());
        service->setConversation("hiking", hiking());
        auto model = session(service, Phase::Ready);
        shots.window("chats", {{"session", QVariant::fromValue(model.get())}},
                     [](QQuickWindow& window) { pick(window, "hiking"); });
    }
    {
        // Outside the room, with Mia seen in it.
        VoiceSample sample;
        voiceEvent(*sample.service, CallSignal::join(), "hiking", "mia", miaSession);
        eventually([&] { return !sample.model->voiceRoom()->seen().isEmpty(); });
        shots.window("voice-room-join", {{"session", QVariant::fromValue(sample.model.get())}},
                     [](QQuickWindow& window) { pick(window, "hiking"); });
    }
    {
        // In the room, muted: Mia linked, Leo still linking, Sam's phone failed.
        VoiceSample sample;
        auto* voice = sample.model->voiceRoom();
        voice->join("hiking");
        eventually([&] { return voice->joinedGroupId() == "hiking"; });
        voiceEvent(*sample.service, CallSignal::join(), "hiking", "mia", miaSession);
        voiceEvent(*sample.service, CallSignal::join(), "hiking", "leo", leoSession);
        voiceEvent(*sample.service, CallSignal::join(), "hiking", "5a3e", phoneSession);
        sample.engine->report(CallLinkState::connected, linkTo(*sample.service, miaSession));
        sample.engine->report(CallLinkState::failed, linkTo(*sample.service, phoneSession));
        voice->setMuted(true);
        eventually([&] { return voice->isMuted() && voice->participants()->count() == 3; });
        shots.window("voice-room-joined", {{"session", QVariant::fromValue(sample.model.get())}},
                     [](QQuickWindow& window) { pick(window, "hiking"); });
    }
    {
        // In the family's room alone, looking at it.
        VoiceSample sample;
        auto* voice = sample.model->voiceRoom();
        voice->join("family");
        eventually([&] { return voice->joinedGroupId() == "family"; });
        shots.window("voice-room-alone", {{"session", QVariant::fromValue(sample.model.get())}},
                     [](QQuickWindow& window) { pick(window, "family"); });
    }
    {
        // In the family's room, looking at the hiking club, whose room has Mia and Leo.
        VoiceSample sample;
        auto* voice = sample.model->voiceRoom();
        voice->join("family");
        eventually([&] { return voice->joinedGroupId() == "family"; });
        voiceEvent(*sample.service, CallSignal::join(), "hiking", "mia", miaSession);
        voiceEvent(*sample.service, CallSignal::join(), "hiking", "leo", leoSession);
        eventually([&] { return voice->seen().value("hiking").toList().size() == 2; });
        shots.window("voice-room-elsewhere",
                     {{"session", QVariant::fromValue(sample.model.get())}},
                     [](QQuickWindow& window) { pick(window, "hiking"); });
    }
    {
        VoiceSample sample;
        sample.engine->setStartFailure(Error(Error::Code::microphoneUnavailable, "no device"));
        sample.model->voiceRoom()->join("hiking");
        eventually([&] {
            return sample.model->voiceRoom()->error() == KannuEnums::ErrorCode::MicrophoneUnavailable;
        });
        shots.window("voice-room-no-microphone",
                     {{"session", QVariant::fromValue(sample.model.get())}},
                     [](QQuickWindow& window) { pick(window, "hiking"); });
    }
    {
        auto service = std::make_shared<FakeChatService>();
        service->setAccounts({sam()});
        service->setSetupStates({AccountSetupState::publishing});
        service->setChats({});
        auto model = session(service, Phase::Ready);
        shots.window("chats-empty", {{"session", QVariant::fromValue(model.get())}});
    }
    {
        auto service = std::make_shared<FakeChatService>();
        service->setAccounts({sam()});
        service->setMemberOutcomes({MemberOutcome::Status::added,
                                    MemberOutcome::Status::notReachable});
        auto model = session(service, Phase::Ready);

        auto* group = model->newGroup();
        group->setName("Hiking club");
        for (const char* npub : {miaNpub, leoNpub}) {
            group->entry()->setReference(npub);
            bool added = false;
            group->entry()->add([&](bool) { added = true; });
            eventually([&] { return added; });
        }
        group->entry()->setReference("mia@example.com");
        bool checked = false;
        group->entry()->add([&](bool) { checked = true; });
        eventually([&] { return checked; });
        shots.view("NewGroupView", "new-group", {{"model", QVariant::fromValue(group)}},
                   {480, 560});

        auto* invite = model->invite("hiking");
        for (const char* npub : {miaNpub, leoNpub}) {
            invite->entry()->setReference(npub);
            bool added = false;
            invite->entry()->add([&](bool) { added = true; });
            eventually([&] { return added; });
        }
        invite->invite();
        eventually([&] { return !invite->isInviting() && !invite->notAdded().isEmpty(); });
        shots.view("InviteView", "invite", {{"model", QVariant::fromValue(invite)}}, {480, 480});

        shots.view("ProfileView", "your-key", {{"session", QVariant::fromValue(model.get())}},
                   {440, 400});
    }
    return shots.failures() == 0 ? 0 : 1;
}
