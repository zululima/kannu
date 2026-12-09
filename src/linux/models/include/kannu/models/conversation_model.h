#pragma once

#include <chrono>
#include <memory>
#include <optional>

#include "kannu/chat_service.h"
#include "kannu/models/rows.h"
#include "kannu/models/view_model.h"

namespace kannu::models {

class ConversationModel final : public ViewModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The session makes it")
    Q_PROPERTY(QString groupId READ groupId CONSTANT)
    Q_PROPERTY(bool isLoaded READ isLoaded NOTIFY conversationChanged)
    Q_PROPERTY(KannuEnums::TitleKind titleKind READ titleKind NOTIFY conversationChanged)
    Q_PROPERTY(QString titleName READ titleName NOTIFY conversationChanged)
    // -1 when Marmot gave none.
    Q_PROPERTY(int titleMemberCount READ titleMemberCount NOTIFY conversationChanged)
    Q_PROPERTY(bool isInvitation READ isInvitation NOTIFY conversationChanged)
    Q_PROPERTY(bool canInvite READ canInvite NOTIFY conversationChanged)
    Q_PROPERTY(kannu::models::RowList* messages READ messages CONSTANT)
    Q_PROPERTY(QString draft READ draft WRITE setDraft NOTIFY draftChanged)
    Q_PROPERTY(bool canSend READ canSend NOTIFY canSendChanged)

public:
    ConversationModel(Account account, std::string groupId, std::shared_ptr<ChatService> service,
                      std::chrono::milliseconds retryInterval = std::chrono::seconds(1),
                      QObject* parent = nullptr);
    ~ConversationModel() override;

    QString groupId() const { return QString::fromStdString(groupId_); }
    bool isLoaded() const { return conversation_.has_value(); }
    KannuEnums::TitleKind titleKind() const;
    QString titleName() const;
    int titleMemberCount() const;
    bool isInvitation() const { return conversation_ && conversation_->isInvitation; }
    bool canInvite() const { return conversation_ && conversation_->canInvite; }
    RowList* messages() { return &messages_; }
    const MessageRows& messageRows() const { return messages_; }
    QString draft() const { return draft_; }
    void setDraft(const QString& draft);
    bool canSend() const;

    // Follows the chat until the model goes away.
    Q_INVOKABLE void observe();
    Q_INVOKABLE void send();
    // Call when a message scrolls into view. Only the newest message moves the read marker, so
    // reading old history marks nothing.
    Q_INVOKABLE void appeared(const QString& messageId);

signals:
    void conversationChanged();
    void draftChanged();
    void canSendChanged();

private:
    void install(Conversation conversation);

    Account account_;
    std::string groupId_;
    std::shared_ptr<ChatService> service_;
    std::chrono::milliseconds retryInterval_;
    std::unique_ptr<Subscription> feed_;
    bool isObserving_ = false;
    std::optional<Conversation> conversation_;
    MessageRows messages_;
    QString draft_;
    bool canSend_ = false;
    std::string lastMarkedRead_;
};

}  // namespace kannu::models
