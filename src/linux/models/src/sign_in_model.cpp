#include "kannu/models/sign_in_model.h"

#include "background.h"

namespace kannu::models {

namespace {

template <typename To, typename From>
To same(From value) {
    return static_cast<To>(static_cast<int>(value));
}
static_assert(int(KannuEnums::SignInStep::KeyPackage) ==
              int(SignInProgress::StepKind::keyPackage));
static_assert(int(KannuEnums::SignInStatus::Skipped) == int(SignInProgress::Status::skipped));
static_assert(int(KannuEnums::SignInAction::ContinueAnyway) ==
              int(SignInProgress::Action::continueAnyway));
static_assert(int(KannuEnums::SignInProblem::Other) == int(SignInProgress::Problem::other));
static_assert(int(KannuEnums::SignInCommand::AcknowledgeDeviceNotice) ==
              int(SignInCommand::Kind::acknowledgeDeviceNotice));

}  // namespace

SignInModel::SignInModel(SignInProgress progress, std::shared_ptr<ChatService> service,
                         QObject* parent)
    : ViewModel(parent), progress_(std::move(progress)), service_(std::move(service)) {}

SignInModel::~SignInModel() = default;

QString SignInModel::accountId() const {
    return QString::fromStdString(progress_.accountId);
}

QVariantList SignInModel::steps() const {
    QVariantList result;
    for (const auto& step : progress_.steps) {
        QVariantList actions;
        for (auto action : step.actions)
            actions.append(QVariant::fromValue(same<KannuEnums::SignInAction>(action)));
        QVariantList problems;
        for (auto problem : step.problems)
            problems.append(QVariant::fromValue(same<KannuEnums::SignInProblem>(problem)));
        result.append(QVariantMap{
            {"kind", QVariant::fromValue(same<KannuEnums::SignInStep>(step.kind))},
            {"status", QVariant::fromValue(same<KannuEnums::SignInStatus>(step.status))},
            {"actions", actions},
            {"problems", problems},
            {"needsAnswer", step.status == SignInProgress::Status::needsInput ||
                                step.status == SignInProgress::Status::failed},
        });
    }
    return result;
}

KannuEnums::SignInStep SignInModel::proposalStep() const {
    return progress_.proposal ? same<KannuEnums::SignInStep>(progress_.proposal->step)
                              : KannuEnums::SignInStep::Relays;
}

QStringList SignInModel::proposalRelays() const {
    QStringList relays;
    if (progress_.proposal)
        for (const auto& relay : progress_.proposal->relays)
            relays.append(QString::fromStdString(relay));
    return relays;
}

bool SignInModel::proposalIsInconclusive() const {
    return progress_.proposal && progress_.proposal->isInconclusive;
}

bool SignInModel::showsDeviceNotice() const {
    for (const auto& step : progress_.steps)
        if (step.kind == SignInProgress::StepKind::deviceNotice &&
            step.status == SignInProgress::Status::needsInput)
            return true;
    return false;
}

KannuEnums::OtherDevices SignInModel::otherDevices() const {
    if (!progress_.otherDevices) return KannuEnums::OtherDevices::None;
    switch (*progress_.otherDevices) {
    case SignInProgress::OtherDevices::noneFound:
        return KannuEnums::OtherDevices::NoneFound;
    case SignInProgress::OtherDevices::possible:
        return KannuEnums::OtherDevices::Possible;
    case SignInProgress::OtherDevices::unknown:
        break;
    }
    return KannuEnums::OtherDevices::Unknown;
}

void SignInModel::run() {
    if (!updates_) {
        QPointer<QObject> guard(this);
        auto onUpdate = [this, guard](SignInProgress update) {
            post(guard, [this, update = std::move(update)] { install(update); });
        };
        inBackground(
            this,
            [service = service_, id = progress_.accountId, onUpdate] {
                return service->signInUpdates(id, onUpdate, {});
            },
            [this](std::unique_ptr<Subscription> subscription) {
                updates_ = std::move(subscription);
            },
            [](const Error&) {});
    }
    resume();
}

void SignInModel::perform(KannuEnums::SignInCommand command, KannuEnums::SignInStep step) {
    send({same<SignInCommand::Kind>(command), same<SignInProgress::StepKind>(step)});
}

void SignInModel::performAction(KannuEnums::SignInAction action, KannuEnums::SignInStep step) {
    send(SignInCommand::forAction(same<SignInProgress::Action>(action),
                                  same<SignInProgress::StepKind>(step)));
}

void SignInModel::send(const SignInCommand& command) {
    if (isWorking_) return;
    setWorking(true);
    inBackground(
        this,
        [service = service_, command, progress = progress_] {
            return service->performSignIn(command, progress);
        },
        [this](SignInProgress update) {
            install(update);
            setWorking(false);
            if (!progress_.needsUser()) resume();
        },
        [this](const Error& error) {
            setWorking(false);
            fail(error);
        });
}

void SignInModel::cancel() {
    if (isWorking_) return;
    setWorking(true);
    inBackground(
        this, [service = service_, id = progress_.accountId] { service->cancelSignIn(id); },
        [this] {
            setWorking(false);
            finish();
        },
        [this](const Error& error) {
            setWorking(false);
            fail(error);
        });
}

void SignInModel::resume() {
    if (isWorking_ || progress_.isReady) return;
    setWorking(true);
    inBackground(
        this,
        [service = service_, id = progress_.accountId] { return service->continueSignIn(id); },
        [this](SignInProgress update) {
            setWorking(false);
            install(update);
        },
        [this](const Error& error) {
            setWorking(false);
            fail(error);
        });
}

void SignInModel::install(const SignInProgress& update) {
    if (update.revision < progress_.revision) return;
    progress_ = update;
    emit progressChanged();
    if (update.isReady) finish();
}

void SignInModel::finish() {
    if (hasFinished_) return;
    hasFinished_ = true;
    emit finished();
}

void SignInModel::setWorking(bool working) {
    if (isWorking_ == working) return;
    isWorking_ = working;
    emit isWorkingChanged();
}

}  // namespace kannu::models
