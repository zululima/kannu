#include "kannu/models/group_models.h"

#include <algorithm>

#include "background.h"

namespace kannu::models {

namespace {

QVariantList notAddedOf(const std::vector<MemberOutcome>& outcomes,
                        const std::vector<Member>& members) {
    QVariantList result;
    for (const auto& outcome : outcomes) {
        if (outcome.status == MemberOutcome::Status::added) continue;
        auto named = std::find_if(members.begin(), members.end(),
                                  [&](const Member& member) { return member.id == outcome.id; });
        result.append(QVariantMap{
            {"memberId", QString::fromStdString(outcome.id)},
            {"npub", QString::fromStdString(named != members.end() ? named->npub : outcome.id)},
            {"status", QVariant::fromValue(
                           static_cast<KannuEnums::OutcomeStatus>(int(outcome.status)))},
        });
    }
    return result;
}
static_assert(int(KannuEnums::OutcomeStatus::LookupIncomplete) ==
              int(MemberOutcome::Status::lookupIncomplete));

}  // namespace

MemberEntry::MemberEntry(Account account, std::shared_ptr<ChatService> service, QObject* parent)
    : QObject(parent), account_(std::move(account)), service_(std::move(service)) {}

void MemberEntry::setReference(const QString& reference) {
    if (reference_ == reference) return;
    reference_ = reference;
    emit referenceChanged();
}

void MemberEntry::add() {
    add([](bool) {});
}

void MemberEntry::add(std::function<void(bool)> done) {
    if (!hasPendingReference()) {
        done(true);
        return;
    }
    inBackground(
        this,
        [service = service_, reference = reference_.toStdString()] {
            return service->resolveMember(reference);
        },
        [this, done](Member member) {
            if (member.id == account_.id) {
                setProblem(KannuEnums::MemberProblem::IsYourself);
                done(false);
                return;
            }
            const auto& listed = members_.rows();
            if (std::find(listed.begin(), listed.end(), member) != listed.end()) {
                setProblem(KannuEnums::MemberProblem::AlreadyListed);
                done(false);
                return;
            }
            auto next = listed;
            next.push_back(member);
            members_.replace(std::move(next));
            emit membersChanged();
            setReference({});
            setProblem(KannuEnums::MemberProblem::None);
            done(true);
        },
        [this, done](const Error&) {
            setProblem(KannuEnums::MemberProblem::NotAKey);
            done(false);
        });
}

void MemberEntry::remove(const QString& memberId) {
    auto next = members_.rows();
    std::erase_if(next, [&](const Member& member) { return member.id == memberId.toStdString(); });
    members_.replace(std::move(next));
    emit membersChanged();
}

void MemberEntry::setProblem(KannuEnums::MemberProblem problem) {
    if (problem_ == problem) return;
    problem_ = problem;
    emit problemChanged();
}

NewGroupModel::NewGroupModel(Account account, std::shared_ptr<ChatService> service,
                             QObject* parent)
    : ViewModel(parent), account_(account), service_(service), entry_(account, service) {}

void NewGroupModel::setName(const QString& name) {
    if (name_ == name) return;
    name_ = name;
    emit nameChanged();
    emit stateChanged();
}

void NewGroupModel::create() {
    if (!canCreate()) return;
    isCreating_ = true;
    emit stateChanged();
    QPointer<QObject> guard(this);
    entry_.add([this, guard](bool added) {
        if (!guard) return;
        if (!added) {
            isCreating_ = false;
            emit stateChanged();
            return;
        }
        inBackground(
            this,
            [service = service_, account = account_, name = name_.trimmed().toStdString(),
             members = entry_.memberList()] { return service->createGroup(name, members, account); },
            [this](GroupCreation creation) {
                isCreating_ = false;
                notAdded_ = notAddedOf(creation.outcomes, entry_.memberList());
                createdGroupId_ = QString::fromStdString(creation.groupId.value_or(""));
                emit stateChanged();
            },
            [this](const Error& error) {
                isCreating_ = false;
                emit stateChanged();
                fail(error);
            });
    });
}

InviteModel::InviteModel(Account account, std::string groupId,
                         std::shared_ptr<ChatService> service, QObject* parent)
    : ViewModel(parent),
      account_(account),
      groupId_(std::move(groupId)),
      service_(service),
      entry_(account, service) {
    connect(&entry_, &MemberEntry::referenceChanged, this, &InviteModel::stateChanged);
    connect(&entry_, &MemberEntry::membersChanged, this, &InviteModel::stateChanged);
}

bool InviteModel::canInvite() const {
    return !isInviting_ && (!entry_.memberList().empty() || entry_.hasPendingReference());
}

void InviteModel::invite() {
    if (!canInvite()) return;
    isInviting_ = true;
    emit stateChanged();
    QPointer<QObject> guard(this);
    entry_.add([this, guard](bool added) {
        if (!guard) return;
        if (!added || entry_.memberList().empty()) {
            isInviting_ = false;
            emit stateChanged();
            return;
        }
        inBackground(
            this,
            [service = service_, account = account_, id = groupId_,
             members = entry_.memberList()] { return service->invite(members, id, account); },
            [this](std::vector<MemberOutcome> outcomes) {
                isInviting_ = false;
                notAdded_ = notAddedOf(outcomes, entry_.memberList());
                isDone_ = notAdded_.isEmpty();
                emit stateChanged();
            },
            [this](const Error& error) {
                isInviting_ = false;
                emit stateChanged();
                fail(error);
            });
    });
}

}  // namespace kannu::models
