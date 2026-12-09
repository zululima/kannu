#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QtQml/qqmlregistration.h>

#include <string>
#include <vector>

#include "kannu/models.h"

namespace kannu::models {

class RowList : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    using QAbstractListModel::QAbstractListModel;

    int count() const { return rowCount(); }

signals:
    void countChanged();
};

// Rows with an id each. An update that only appends or changes rows keeps the rest, so a view
// keeps its place when a message arrives.
template <typename Row>
class Rows : public RowList {
public:
    using RowList::RowList;

    int rowCount(const QModelIndex& parent = {}) const override {
        return parent.isValid() ? 0 : static_cast<int>(rows_.size());
    }

    const std::vector<Row>& rows() const { return rows_; }

    void replace(std::vector<Row> next) {
        const std::size_t before = rows_.size();
        bool keepsOrder = next.size() >= before;
        for (std::size_t i = 0; keepsOrder && i < before; ++i)
            keepsOrder = key(rows_[i]) == key(next[i]);
        if (!keepsOrder) {
            beginResetModel();
            rows_ = std::move(next);
            endResetModel();
        } else {
            for (std::size_t i = 0; i < before; ++i) {
                if (rows_[i] == next[i]) continue;
                rows_[i] = next[i];
                emit dataChanged(index(int(i)), index(int(i)));
            }
            if (next.size() > before) {
                beginInsertRows({}, int(before), int(next.size()) - 1);
                rows_.insert(rows_.end(), std::make_move_iterator(next.begin() + before),
                             std::make_move_iterator(next.end()));
                endInsertRows();
            }
        }
        if (rows_.size() != before) emit countChanged();
    }

protected:
    virtual std::string key(const Row& row) const = 0;

    std::vector<Row> rows_;
};

class ChatRows final : public Rows<Chat> {
public:
    enum Role {
        ChatId = Qt::UserRole + 1,
        TitleKind,
        TitleName,
        // -1 when Marmot gave none.
        TitleMemberCount,
        IsInvitation,
        HasPreview,
        PreviewContentKind,
        PreviewText,
        PreviewSystemKind,
        PreviewActorName,
        PreviewSubjectName,
        PreviewGroupName,
        // Empty when Marmot gave none.
        PreviewSenderName,
        PreviewIsOwn,
        PreviewSentAt,
        UnreadCount,
        LastActivity,
    };

    using Rows::Rows;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    std::string key(const Chat& chat) const override { return chat.id; }
};

class MessageRows final : public Rows<ChatMessage> {
public:
    enum Role {
        MessageId = Qt::UserRole + 1,
        SenderId,
        SenderName,
        IsOwn,
        ContentKind,
        Text,
        SystemKind,
        ActorName,
        SubjectName,
        GroupName,
        SentAt,
        Delivery,
    };

    using Rows::Rows;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    std::string key(const ChatMessage& message) const override { return message.id; }
};

class MemberRows final : public Rows<Member> {
public:
    enum Role { MemberId = Qt::UserRole + 1, Npub };

    using Rows::Rows;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    std::string key(const Member& member) const override { return member.id; }
};

QDateTime dateTime(Timestamp seconds);

}  // namespace kannu::models
