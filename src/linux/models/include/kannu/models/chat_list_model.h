#pragma once

#include <QVariantMap>

#include <chrono>
#include <memory>

#include "kannu/chat_service.h"
#include "kannu/models/rows.h"
#include "kannu/models/view_model.h"

namespace kannu::models {

class ChatListModel final : public ViewModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The session makes it")
    Q_PROPERTY(kannu::models::RowList* chats READ chats CONSTANT)
    Q_PROPERTY(kannu::models::RowList* invitations READ invitations CONSTANT)
    Q_PROPERTY(bool isLoaded READ isLoaded NOTIFY isLoadedChanged)
    // The invitation being accepted or declined, empty when none is.
    Q_PROPERTY(QString answering READ answering NOTIFY answeringChanged)
    // By chat id, {titleKind, titleName, titleMemberCount}, for a view that names a chat it does
    // not list, such as the bar of the voice room the device is in.
    Q_PROPERTY(QVariantMap titles READ titles NOTIFY titlesChanged)

public:
    ChatListModel(Account account, std::shared_ptr<ChatService> service,
                  std::chrono::milliseconds retryInterval = std::chrono::seconds(1),
                  QObject* parent = nullptr);
    ~ChatListModel() override;

    RowList* chats() { return &chats_; }
    RowList* invitations() { return &invitations_; }
    const ChatRows& chatRows() const { return chats_; }
    const ChatRows& invitationRows() const { return invitations_; }
    bool isLoaded() const { return isLoaded_; }
    QString answering() const { return answering_; }
    QVariantMap titles() const { return titles_; }

    // Follows the account's chat list until the model goes away.
    Q_INVOKABLE void observe();
    Q_INVOKABLE void accept(const QString& groupId);
    Q_INVOKABLE void decline(const QString& groupId);

signals:
    void isLoadedChanged();
    void answeringChanged();
    void titlesChanged();

private:
    void install(const std::vector<Chat>& rows);
    void answer(const QString& groupId, bool accept);

    Account account_;
    std::shared_ptr<ChatService> service_;
    std::chrono::milliseconds retryInterval_;
    std::unique_ptr<Subscription> feed_;
    bool isObserving_ = false;
    ChatRows chats_;
    ChatRows invitations_;
    bool isLoaded_ = false;
    QString answering_;
    QVariantMap titles_;
};

}  // namespace kannu::models
