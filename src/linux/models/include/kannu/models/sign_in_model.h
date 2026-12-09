#pragma once

#include <QStringList>
#include <QVariantList>

#include <memory>

#include "kannu/chat_service.h"
#include "kannu/models/view_model.h"

namespace kannu::models {

// Shows Marmot's checks on an existing key and passes on the user's answers. Marmot publishes
// nothing for the key before the user approves it.
class SignInModel final : public ViewModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The session makes it")
    Q_PROPERTY(QString accountId READ accountId NOTIFY progressChanged)
    Q_PROPERTY(bool isReady READ isReady NOTIFY progressChanged)
    Q_PROPERTY(bool needsUser READ needsUser NOTIFY progressChanged)
    // Each step as a map: kind (SignInStep), status (SignInStatus), actions (SignInAction list),
    // problems (SignInProblem list), needsAnswer (bool).
    Q_PROPERTY(QVariantList steps READ steps NOTIFY progressChanged)
    Q_PROPERTY(bool hasProposal READ hasProposal NOTIFY progressChanged)
    Q_PROPERTY(KannuEnums::SignInStep proposalStep READ proposalStep NOTIFY progressChanged)
    Q_PROPERTY(QStringList proposalRelays READ proposalRelays NOTIFY progressChanged)
    Q_PROPERTY(bool proposalIsInconclusive READ proposalIsInconclusive NOTIFY progressChanged)
    // True while the device notice waits for the user.
    Q_PROPERTY(bool showsDeviceNotice READ showsDeviceNotice NOTIFY progressChanged)
    Q_PROPERTY(KannuEnums::OtherDevices otherDevices READ otherDevices NOTIFY progressChanged)
    Q_PROPERTY(bool isWorking READ isWorking NOTIFY isWorkingChanged)

public:
    SignInModel(SignInProgress progress, std::shared_ptr<ChatService> service,
                QObject* parent = nullptr);
    ~SignInModel() override;

    const SignInProgress& progress() const { return progress_; }
    QString accountId() const;
    bool isReady() const { return progress_.isReady; }
    bool needsUser() const { return progress_.needsUser(); }
    QVariantList steps() const;
    bool hasProposal() const { return progress_.proposal.has_value(); }
    KannuEnums::SignInStep proposalStep() const;
    QStringList proposalRelays() const;
    bool proposalIsInconclusive() const;
    bool showsDeviceNotice() const;
    KannuEnums::OtherDevices otherDevices() const;
    bool isWorking() const { return isWorking_; }

    // Follows the checks until the model goes away.
    Q_INVOKABLE void run();
    Q_INVOKABLE void perform(KannuEnums::SignInCommand command,
                             KannuEnums::SignInStep step = KannuEnums::SignInStep::Profile);
    // What a button for an action offered at a step does.
    Q_INVOKABLE void performAction(KannuEnums::SignInAction action, KannuEnums::SignInStep step);
    Q_INVOKABLE void cancel();

signals:
    void progressChanged();
    void isWorkingChanged();
    // The key signed in, or the sign-in was cancelled.
    void finished();

private:
    void send(const SignInCommand& command);
    void resume();
    void install(const SignInProgress& update);
    void finish();
    void setWorking(bool working);

    SignInProgress progress_;
    std::shared_ptr<ChatService> service_;
    std::unique_ptr<Subscription> updates_;
    bool isWorking_ = false;
    bool hasFinished_ = false;
};

}  // namespace kannu::models
