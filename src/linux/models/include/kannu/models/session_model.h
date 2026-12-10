#pragma once

#include <QPointer>
#include <QTimer>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>

#include "kannu/call_engine.h"
#include "kannu/chat_service.h"
#include "kannu/models/chat_list_model.h"
#include "kannu/models/conversation_model.h"
#include "kannu/models/group_models.h"
#include "kannu/models/sign_in_model.h"
#include "kannu/models/view_model.h"
#include "kannu/models/voice_room_model.h"

namespace kannu::models {

// What the app shows first: nothing yet, the welcome screen, the checks on an existing key, or
// the chats of the account on this device. It makes the model of every other screen.
class SessionModel final : public ViewModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The app makes it")
    Q_PROPERTY(KannuEnums::Phase phase READ phase NOTIFY phaseChanged)
    // Why the storage could not be opened, while the phase is Unavailable.
    Q_PROPERTY(KannuEnums::ErrorCode unavailableError READ unavailableError NOTIFY phaseChanged)
    Q_PROPERTY(QString unavailableDetail READ unavailableDetail NOTIFY phaseChanged)
    Q_PROPERTY(kannu::models::SignInModel* signIn READ signIn NOTIFY phaseChanged)
    Q_PROPERTY(QString accountId READ accountId NOTIFY phaseChanged)
    Q_PROPERTY(QString npub READ npub NOTIFY phaseChanged)
    Q_PROPERTY(QString displayName READ displayName NOTIFY phaseChanged)
    // None once the account's relay lists and KeyPackage are published.
    Q_PROPERTY(KannuEnums::SetupState pendingSetup READ pendingSetup NOTIFY pendingSetupChanged)
    Q_PROPERTY(bool isWorking READ isWorking NOTIFY isWorkingChanged)
    // The account's voice rooms, for as long as it is signed in. Null without an engine.
    Q_PROPERTY(kannu::models::VoiceRoomModel* voiceRoom READ voiceRoom NOTIFY phaseChanged)

public:
    using ServiceFactory = std::function<std::shared_ptr<ChatService>()>;
    using EngineFactory = std::function<std::shared_ptr<CallEngine>()>;

    // Without makeEngine the session has no voice room.
    explicit SessionModel(ServiceFactory makeService,
                          std::chrono::milliseconds setupPollInterval = std::chrono::seconds(1),
                          EngineFactory makeEngine = {}, QObject* parent = nullptr);
    ~SessionModel() override;

    KannuEnums::Phase phase() const { return phase_; }
    KannuEnums::ErrorCode unavailableError() const { return unavailableError_; }
    QString unavailableDetail() const { return unavailableDetail_; }
    SignInModel* signIn() const { return signIn_; }
    QString accountId() const;
    QString npub() const;
    QString displayName() const;
    KannuEnums::SetupState pendingSetup() const { return pendingSetup_; }
    bool isWorking() const { return isWorking_; }
    VoiceRoomModel* voiceRoom() const { return voiceRoom_; }
    const std::optional<Account>& account() const { return account_; }
    const std::shared_ptr<ChatService>& service() const { return service_; }

    Q_INVOKABLE void load();
    Q_INVOKABLE void createAccount();
    Q_INVOKABLE void signInWithKey(const QString& secretKey);
    // Call when the app comes back to the front or the network returns.
    Q_INVOKABLE void becameActive();

    // The models of the other screens, for the account that is signed in; null before that.
    // The session owns them and keeps one of each kind: a call deletes the one it made before,
    // so a screen that closes stops following its chat.
    Q_INVOKABLE kannu::models::ChatListModel* chatList();
    Q_INVOKABLE kannu::models::ConversationModel* conversation(const QString& groupId);
    Q_INVOKABLE kannu::models::NewGroupModel* newGroup();
    Q_INVOKABLE kannu::models::InviteModel* invite(const QString& groupId);

signals:
    void phaseChanged();
    void pendingSetupChanged();
    void isWorkingChanged();

private:
    struct FirstAccount {
        std::optional<Account> account;
        std::optional<SignInProgress> pending;
    };

    void showFirstAccount(bool onFailureWelcome);
    void show(const FirstAccount& first);
    void showSignIn(const SignInProgress& progress);
    void enter(const Account& account);
    void watchSetup();
    void setPhase(KannuEnums::Phase phase);
    void setWorking(bool working);
    template <typename Work, typename Done>
    void work(Work body, Done done);

    ServiceFactory makeService_;
    EngineFactory makeEngine_;
    VoiceRoomModel* voiceRoom_ = nullptr;
    std::shared_ptr<ChatService> service_;
    bool isLoading_ = false;
    KannuEnums::Phase phase_ = KannuEnums::Phase::Loading;
    KannuEnums::ErrorCode unavailableError_ = KannuEnums::ErrorCode::None;
    QString unavailableDetail_;
    SignInModel* signIn_ = nullptr;
    std::optional<Account> account_;
    KannuEnums::SetupState pendingSetup_ = KannuEnums::SetupState::None;
    bool isWorking_ = false;
    QTimer setupWatch_;
    QPointer<ChatListModel> chatList_;
    QPointer<ConversationModel> conversation_;
    QPointer<NewGroupModel> newGroup_;
    QPointer<InviteModel> invite_;
};

}  // namespace kannu::models
