#include "kannu/models/rows.h"

#include "kannu/models/enums.h"

namespace kannu::models {

namespace {

QString qs(const std::string& text) {
    return QString::fromStdString(text);
}

QString qs(const std::optional<std::string>& text) {
    return text ? QString::fromStdString(*text) : QString();
}

// The Qt enums list the core's values in the same order.
template <typename To, typename From>
To same(From value) {
    return static_cast<To>(static_cast<int>(value));
}
static_assert(int(KannuEnums::TitleKind::Unavailable) == int(ChatTitle::Kind::unavailable));
static_assert(int(KannuEnums::SystemEventKind::Other) == int(SystemEvent::Kind::other));

KannuEnums::ContentKind contentKind(const MessageContent& content) {
    if (std::holds_alternative<SystemEvent>(content)) return KannuEnums::ContentKind::System;
    if (std::holds_alternative<DeletedMessage>(content)) return KannuEnums::ContentKind::Deleted;
    return KannuEnums::ContentKind::Text;
}

QString textOf(const MessageContent& content) {
    const auto* text = std::get_if<std::string>(&content);
    return text ? qs(*text) : QString();
}

const SystemEvent* systemOf(const MessageContent& content) {
    return std::get_if<SystemEvent>(&content);
}

KannuEnums::Delivery delivery(const std::optional<Delivery>& value) {
    if (!value) return KannuEnums::Delivery::None;
    switch (*value) {
    case Delivery::pending:
        return KannuEnums::Delivery::Pending;
    case Delivery::sent:
        return KannuEnums::Delivery::Sent;
    case Delivery::failed:
        return KannuEnums::Delivery::Failed;
    }
    return KannuEnums::Delivery::None;
}

}  // namespace

QDateTime dateTime(Timestamp seconds) {
    return QDateTime::fromSecsSinceEpoch(static_cast<qint64>(seconds));
}

QVariant ChatRows::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= rowCount()) return {};
    const Chat& chat = rows_[std::size_t(index.row())];
    const auto& preview = chat.preview;
    const SystemEvent* system = preview ? systemOf(preview->content) : nullptr;
    switch (role) {
    case ChatId:
        return qs(chat.id);
    case TitleKind:
        return QVariant::fromValue(same<KannuEnums::TitleKind>(chat.title.kind));
    case TitleName:
        return qs(chat.title.name);
    case TitleMemberCount:
        return chat.title.memberCount.value_or(-1);
    case IsInvitation:
        return chat.isInvitation;
    case HasPreview:
        return preview.has_value();
    case PreviewContentKind:
        return QVariant::fromValue(preview ? contentKind(preview->content)
                                           : KannuEnums::ContentKind::Text);
    case PreviewText:
        return preview ? textOf(preview->content) : QString();
    case PreviewSystemKind:
        return QVariant::fromValue(system ? same<KannuEnums::SystemEventKind>(system->kind)
                                          : KannuEnums::SystemEventKind::Other);
    case PreviewActorName:
        return system ? qs(system->actorName) : QString();
    case PreviewSubjectName:
        return system ? qs(system->subjectName) : QString();
    case PreviewGroupName:
        return system ? qs(system->groupName) : QString();
    case PreviewSenderName:
        return preview ? qs(preview->senderName) : QString();
    case PreviewIsOwn:
        return preview && preview->isOwn;
    case PreviewSentAt:
        return preview ? dateTime(preview->sentAt) : QDateTime();
    case UnreadCount:
        return chat.unreadCount;
    case LastActivity:
        return dateTime(chat.lastActivity);
    }
    return {};
}

QHash<int, QByteArray> ChatRows::roleNames() const {
    return {
        {ChatId, "chatId"},
        {TitleKind, "titleKind"},
        {TitleName, "titleName"},
        {TitleMemberCount, "titleMemberCount"},
        {IsInvitation, "isInvitation"},
        {HasPreview, "hasPreview"},
        {PreviewContentKind, "previewContentKind"},
        {PreviewText, "previewText"},
        {PreviewSystemKind, "previewSystemKind"},
        {PreviewActorName, "previewActorName"},
        {PreviewSubjectName, "previewSubjectName"},
        {PreviewGroupName, "previewGroupName"},
        {PreviewSenderName, "previewSenderName"},
        {PreviewIsOwn, "previewIsOwn"},
        {PreviewSentAt, "previewSentAt"},
        {UnreadCount, "unreadCount"},
        {LastActivity, "lastActivity"},
    };
}

QVariant MessageRows::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= rowCount()) return {};
    const ChatMessage& message = rows_[std::size_t(index.row())];
    const SystemEvent* system = systemOf(message.content);
    switch (role) {
    case MessageId:
        return qs(message.id);
    case SenderId:
        return qs(message.senderId);
    case SenderName:
        return qs(message.senderName);
    case IsOwn:
        return message.isOwn;
    case ContentKind:
        return QVariant::fromValue(contentKind(message.content));
    case Text:
        return textOf(message.content);
    case SystemKind:
        return QVariant::fromValue(system ? same<KannuEnums::SystemEventKind>(system->kind)
                                          : KannuEnums::SystemEventKind::Other);
    case ActorName:
        return system ? qs(system->actorName) : QString();
    case SubjectName:
        return system ? qs(system->subjectName) : QString();
    case GroupName:
        return system ? qs(system->groupName) : QString();
    case SentAt:
        return dateTime(message.sentAt);
    case Delivery:
        return QVariant::fromValue(delivery(message.delivery));
    }
    return {};
}

QHash<int, QByteArray> MessageRows::roleNames() const {
    return {
        {MessageId, "messageId"},
        {SenderId, "senderId"},
        {SenderName, "senderName"},
        {IsOwn, "isOwn"},
        {ContentKind, "contentKind"},
        {Text, "text"},
        {SystemKind, "systemKind"},
        {ActorName, "actorName"},
        {SubjectName, "subjectName"},
        {GroupName, "groupName"},
        {SentAt, "sentAt"},
        {Delivery, "delivery"},
    };
}

QVariant MemberRows::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= rowCount()) return {};
    const Member& member = rows_[std::size_t(index.row())];
    switch (role) {
    case MemberId:
        return qs(member.id);
    case Npub:
        return qs(member.npub);
    }
    return {};
}

QHash<int, QByteArray> MemberRows::roleNames() const {
    return {{MemberId, "memberId"}, {Npub, "npub"}};
}

}  // namespace kannu::models
