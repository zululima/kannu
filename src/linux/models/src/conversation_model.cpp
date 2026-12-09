#include "kannu/models/conversation_model.h"

#include <QTimer>

#include "background.h"

namespace kannu::models {

ConversationModel::ConversationModel(Account account, std::string groupId,
                                     std::shared_ptr<ChatService> service,
                                     std::chrono::milliseconds retryInterval, QObject* parent)
    : ViewModel(parent),
      account_(std::move(account)),
      groupId_(std::move(groupId)),
      service_(std::move(service)),
      retryInterval_(retryInterval) {}

ConversationModel::~ConversationModel() = default;

KannuEnums::TitleKind ConversationModel::titleKind() const {
    if (!conversation_) return KannuEnums::TitleKind::Unavailable;
    return static_cast<KannuEnums::TitleKind>(int(conversation_->title.kind));
}

QString ConversationModel::titleName() const {
    return conversation_ ? QString::fromStdString(conversation_->title.name) : QString();
}

int ConversationModel::titleMemberCount() const {
    return conversation_ ? conversation_->title.memberCount.value_or(-1) : -1;
}

void ConversationModel::setDraft(const QString& draft) {
    if (draft_ == draft) return;
    draft_ = draft;
    emit draftChanged();
    if (canSend() != canSend_) {
        canSend_ = canSend();
        emit canSendChanged();
    }
}

bool ConversationModel::canSend() const {
    return conversation_ && conversation_->canSend && !draft_.trimmed().isEmpty();
}

void ConversationModel::observe() {
    if (isObserving_) return;
    isObserving_ = true;
    QPointer<QObject> guard(this);
    auto onUpdate = [this, guard](Conversation update) {
        post(guard, [this, update = std::move(update)]() mutable { install(std::move(update)); });
    };
    auto onError = [this, guard](const Error& error) {
        post(guard, [this, error] { fail(error); });
    };
    inBackground(
        this,
        [service = service_, account = account_, id = groupId_, onUpdate, onError] {
            return service->conversation(id, account, onUpdate, onError);
        },
        [this](std::unique_ptr<Subscription> feed) { feed_ = std::move(feed); },
        [this](const Error& error) {
            isObserving_ = false;
            if (error.code() == Error::Code::notReady)
                QTimer::singleShot(retryInterval_, this, &ConversationModel::observe);
            else
                fail(error);
        });
}

void ConversationModel::install(Conversation conversation) {
    messages_.replace(conversation.messages);
    conversation_ = std::move(conversation);
    emit conversationChanged();
    if (canSend() != canSend_) {
        canSend_ = canSend();
        emit canSendChanged();
    }
}

void ConversationModel::send() {
    if (!canSend()) return;
    const QString text = draft_.trimmed();
    setDraft({});
    inBackground(
        this,
        [service = service_, account = account_, id = groupId_, text = text.toStdString()] {
            service->sendText(text, id, account);
        },
        [] {},
        [this, text](const Error& error) {
            if (draft_.isEmpty()) setDraft(text);
            fail(error);
        });
}

void ConversationModel::appeared(const QString& messageId) {
    const auto& rows = messages_.rows();
    if (rows.empty()) return;
    const ChatMessage& newest = rows.back();
    const std::string id = messageId.toStdString();
    if (newest.id != id || id == lastMarkedRead_ ||
        !std::holds_alternative<std::string>(newest.content))
        return;
    lastMarkedRead_ = id;
    inBackground(
        this,
        [service = service_, account = account_, group = groupId_, id] {
            service->markRead(id, group, account);
        },
        [] {}, [](const Error&) {});
}

}  // namespace kannu::models
