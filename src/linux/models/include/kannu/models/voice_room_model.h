#pragma once

#include <QVariantMap>

#include <memory>

#include "kannu/call_engine.h"
#include "kannu/chat_service.h"
#include "kannu/models/rows.h"
#include "kannu/models/view_model.h"
#include "kannu/voice_room.h"

namespace kannu::models {

class ParticipantRows final : public Rows<VoiceRoom::Participant> {
public:
    enum Role {
        AccountId = Qt::UserRole + 1,
        SessionId,
        // Empty when the group's member list has no name for the account.
        Name,
        IsOwnAccount,
        Link,
    };

    using Rows::Rows;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    std::string key(const VoiceRoom::Participant& participant) const override {
        return participant.id.accountId + "/" + participant.id.sessionId;
    }
};

// The account's voice rooms on this device, for every view that shows one, as VoiceRoomModel on
// the Mac. The rules are kannu_core's VoiceRoom.
class VoiceRoomModel final : public ViewModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The session makes it")
    // Empty while this device is in no room.
    Q_PROPERTY(QString joinedGroupId READ joinedGroupId NOTIFY joinedGroupIdChanged)
    Q_PROPERTY(bool isJoining READ isJoining NOTIFY isJoiningChanged)
    Q_PROPERTY(bool isMuted READ isMuted NOTIFY isMutedChanged)
    // The other devices in the joined room.
    Q_PROPERTY(kannu::models::RowList* participants READ participants CONSTANT)
    // By group id, the devices seen in a room this device is not in: a list of {name,
    // isOwnAccount}, name empty when the member list has none.
    Q_PROPERTY(QVariantMap seen READ seen NOTIFY seenChanged)

public:
    VoiceRoomModel(Account account, std::shared_ptr<ChatService> service,
                   std::shared_ptr<CallEngine> engine, QObject* parent = nullptr);
    ~VoiceRoomModel() override;

    QString joinedGroupId() const { return joinedGroupId_; }
    bool isJoining() const { return isJoining_; }
    bool isMuted() const { return isMuted_; }
    RowList* participants() { return &participants_; }
    const ParticipantRows& participantRows() const { return participants_; }
    QVariantMap seen() const { return seen_; }

    Q_INVOKABLE void join(const QString& groupId);
    Q_INVOKABLE void leave();
    Q_INVOKABLE void setMuted(bool muted);

signals:
    void joinedGroupIdChanged();
    void isJoiningChanged();
    void isMutedChanged();
    void seenChanged();

private:
    void install(const VoiceRoom::State& state);

    std::shared_ptr<VoiceRoom> room_;
    std::unique_ptr<Subscription> changes_;
    QString joinedGroupId_;
    bool isJoining_ = false;
    bool isMuted_ = false;
    ParticipantRows participants_;
    QVariantMap seen_;
};

}  // namespace kannu::models
