#include "kannu/models/voice_room_model.h"

#include <QThreadPool>

#include "background.h"

namespace kannu::models {

namespace {

KannuEnums::LinkState linkState(const std::optional<CallLinkState>& link) {
    if (!link) return KannuEnums::LinkState::None;
    switch (*link) {
    case CallLinkState::connecting:
        return KannuEnums::LinkState::Connecting;
    case CallLinkState::connected:
        return KannuEnums::LinkState::Connected;
    case CallLinkState::failed:
        break;
    }
    return KannuEnums::LinkState::Failed;
}

}  // namespace

QVariant ParticipantRows::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= rowCount()) return {};
    const auto& participant = rows_[std::size_t(index.row())];
    switch (role) {
    case AccountId:
        return QString::fromStdString(participant.id.accountId);
    case SessionId:
        return QString::fromStdString(participant.id.sessionId);
    case Name:
        return QString::fromStdString(participant.name.value_or(""));
    case IsOwnAccount:
        return participant.isOwnAccount;
    case Link:
        return QVariant::fromValue(linkState(participant.link));
    }
    return {};
}

QHash<int, QByteArray> ParticipantRows::roleNames() const {
    return {{AccountId, "accountId"},
            {SessionId, "sessionId"},
            {Name, "name"},
            {IsOwnAccount, "isOwnAccount"},
            {Link, "link"}};
}

VoiceRoomModel::VoiceRoomModel(Account account, std::shared_ptr<ChatService> service,
                               std::shared_ptr<CallEngine> engine, QObject* parent)
    : ViewModel(parent),
      room_(std::make_shared<VoiceRoom>(std::move(account), std::move(service),
                                        std::move(engine))) {
    QPointer<QObject> guard(this);
    changes_ = room_->changes([this, guard](const VoiceRoom::State& state) {
        post(guard, [this, state] { install(state); });
    });
}

VoiceRoomModel::~VoiceRoomModel() {
    changes_.reset();
    // The room leaves when it goes, which waits for the leave to be sent.
    QThreadPool::globalInstance()->start([room = std::move(room_)] {});
}

void VoiceRoomModel::join(const QString& groupId) {
    inBackground(
        this, [room = room_, groupId = groupId.toStdString()] { room->join(groupId); }, [] {},
        [this](const Error& error) { fail(error); });
}

void VoiceRoomModel::leave() {
    inBackground(
        this, [room = room_] { room->leave(); }, [] {}, [this](const Error& error) { fail(error); });
}

void VoiceRoomModel::setMuted(bool muted) {
    inBackground(
        this, [room = room_, muted] { room->setMuted(muted); }, [] {},
        [this](const Error& error) { fail(error); });
}

void VoiceRoomModel::install(const VoiceRoom::State& state) {
    const QString joined = QString::fromStdString(state.joinedGroupId.value_or(""));
    if (joined != joinedGroupId_) {
        joinedGroupId_ = joined;
        emit joinedGroupIdChanged();
    }
    if (state.isJoining != isJoining_) {
        isJoining_ = state.isJoining;
        emit isJoiningChanged();
    }
    if (state.isMuted != isMuted_) {
        isMuted_ = state.isMuted;
        emit isMutedChanged();
    }
    participants_.replace(state.participants);
    QVariantMap seen;
    for (const auto& [groupId, participants] : state.seen) {
        QVariantList list;
        for (const auto& participant : participants)
            list.append(QVariantMap{{"name", QString::fromStdString(participant.name.value_or(""))},
                                    {"isOwnAccount", participant.isOwnAccount}});
        seen.insert(QString::fromStdString(groupId), list);
    }
    if (seen != seen_) {
        seen_ = seen;
        emit seenChanged();
    }
}

}  // namespace kannu::models
