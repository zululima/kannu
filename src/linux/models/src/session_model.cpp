#include "kannu/models/session_model.h"

#include "background.h"
#include "kannu/models/chat_list_model.h"
#include "kannu/models/conversation_model.h"
#include "kannu/models/group_models.h"

namespace kannu::models {

namespace {

KannuEnums::SetupState setupState(AccountSetupState state) {
    using State = KannuEnums::SetupState;
    switch (state) {
    case AccountSetupState::initializing:
        return State::Initializing;
    case AccountSetupState::localReady:
        return State::LocalReady;
    case AccountSetupState::publishing:
        return State::Publishing;
    case AccountSetupState::networkReady:
        return State::NetworkReady;
    case AccountSetupState::recoveryRequired:
        break;
    }
    return State::RecoveryRequired;
}

}  // namespace

SessionModel::SessionModel(ServiceFactory makeService,
                           std::chrono::milliseconds setupPollInterval, EngineFactory makeEngine,
                           QObject* parent)
    : ViewModel(parent), makeService_(std::move(makeService)), makeEngine_(std::move(makeEngine)) {
    setupWatch_.setSingleShot(true);
    setupWatch_.setInterval(setupPollInterval);
    connect(&setupWatch_, &QTimer::timeout, this, &SessionModel::watchSetup);
}

SessionModel::~SessionModel() = default;

QString SessionModel::accountId() const {
    return account_ ? QString::fromStdString(account_->id) : QString();
}

QString SessionModel::npub() const {
    return account_ ? QString::fromStdString(account_->npub) : QString();
}

QString SessionModel::displayName() const {
    return account_ ? QString::fromStdString(account_->displayName) : QString();
}

void SessionModel::load() {
    if (service_ || isLoading_) return;
    isLoading_ = true;
    inBackground(
        this,
        [make = makeService_] {
            std::shared_ptr<ChatService> service = make();
            service->start();
            FirstAccount first;
            const auto accounts = service->accounts();
            if (!accounts.empty()) {
                first.account = accounts.front();
                first.pending = service->pendingSignIn(accounts.front().id);
            }
            return std::make_pair(service, first);
        },
        [this](std::pair<std::shared_ptr<ChatService>, FirstAccount> loaded) {
            isLoading_ = false;
            service_ = std::move(loaded.first);
            show(loaded.second);
        },
        [this](const Error& error) {
            isLoading_ = false;
            unavailableError_ = errorCode(error.code());
            unavailableDetail_ = unavailableError_ == KannuEnums::ErrorCode::Other
                                     ? QString::fromUtf8(error.what())
                                     : QString();
            setPhase(KannuEnums::Phase::Unavailable);
        });
}

void SessionModel::createAccount() {
    work([service = service_] { return service->createAccount(); },
         [this](Account account) { enter(account); });
}

void SessionModel::signInWithKey(const QString& secretKey) {
    work([service = service_, key = secretKey.toStdString()] { return service->beginSignIn(key); },
         [this](SignInProgress progress) { showSignIn(progress); });
}

void SessionModel::becameActive() {
    if (!service_) return;
    inBackground(
        this, [service = service_] { service->connectivityRestored(); }, [] {},
        [](const Error&) {});
}

namespace {

template <typename Model>
Model* replace(QPointer<Model>& slot, Model* next) {
    if (slot) slot->deleteLater();
    slot = next;
    return next;
}

}  // namespace

ChatListModel* SessionModel::chatList() {
    if (!service_ || !account_) return nullptr;
    return replace(chatList_, new ChatListModel(*account_, service_, std::chrono::seconds(1), this));
}

ConversationModel* SessionModel::conversation(const QString& groupId) {
    if (!service_ || !account_ || groupId.isEmpty()) return nullptr;
    return replace(conversation_, new ConversationModel(*account_, groupId.toStdString(), service_,
                                                        std::chrono::seconds(1), this));
}

NewGroupModel* SessionModel::newGroup() {
    if (!service_ || !account_) return nullptr;
    return replace(newGroup_, new NewGroupModel(*account_, service_, this));
}

InviteModel* SessionModel::invite(const QString& groupId) {
    if (!service_ || !account_ || groupId.isEmpty()) return nullptr;
    return replace(invite_, new InviteModel(*account_, groupId.toStdString(), service_, this));
}

void SessionModel::showFirstAccount(bool onFailureWelcome) {
    inBackground(
        this,
        [service = service_] {
            FirstAccount first;
            const auto accounts = service->accounts();
            if (!accounts.empty()) {
                first.account = accounts.front();
                first.pending = service->pendingSignIn(accounts.front().id);
            }
            return first;
        },
        [this](FirstAccount first) { show(first); },
        [this, onFailureWelcome](const Error& error) {
            fail(error);
            if (onFailureWelcome) setPhase(KannuEnums::Phase::Welcome);
        });
}

void SessionModel::show(const FirstAccount& first) {
    if (!first.account) {
        setPhase(KannuEnums::Phase::Welcome);
    } else if (first.pending) {
        showSignIn(*first.pending);
    } else {
        enter(*first.account);
    }
}

void SessionModel::showSignIn(const SignInProgress& progress) {
    if (signIn_) signIn_->deleteLater();
    signIn_ = new SignInModel(progress, service_, this);
    connect(signIn_, &SignInModel::finished, this, [this] { showFirstAccount(true); });
    setPhase(KannuEnums::Phase::SigningIn);
}

void SessionModel::enter(const Account& account) {
    account_ = account;
    if (signIn_) {
        signIn_->deleteLater();
        signIn_ = nullptr;
    }
    if (makeEngine_ && !voiceRoom_)
        voiceRoom_ = new VoiceRoomModel(account, service_, makeEngine_(), this);
    setPhase(KannuEnums::Phase::Ready);
    watchSetup();
}

void SessionModel::watchSetup() {
    setupWatch_.stop();
    if (!service_ || !account_) return;
    inBackground(
        this, [service = service_, account = *account_] { return service->setupState(account); },
        [this](AccountSetupState state) {
            const auto pending = state == AccountSetupState::networkReady
                                     ? KannuEnums::SetupState::None
                                     : setupState(state);
            if (pending != pendingSetup_) {
                pendingSetup_ = pending;
                emit pendingSetupChanged();
            }
            if (state != AccountSetupState::networkReady &&
                state != AccountSetupState::recoveryRequired)
                setupWatch_.start();
        },
        [](const Error&) {});
}

void SessionModel::setPhase(KannuEnums::Phase phase) {
    phase_ = phase;
    emit phaseChanged();
}

void SessionModel::setWorking(bool working) {
    if (isWorking_ == working) return;
    isWorking_ = working;
    emit isWorkingChanged();
}

template <typename Work, typename Done>
void SessionModel::work(Work body, Done done) {
    if (!service_ || isWorking_) return;
    setWorking(true);
    inBackground(
        this, std::move(body),
        [this, done = std::move(done)](auto result) mutable {
            setWorking(false);
            done(std::move(result));
        },
        [this](const Error& error) {
            setWorking(false);
            fail(error);
        });
}

}  // namespace kannu::models
