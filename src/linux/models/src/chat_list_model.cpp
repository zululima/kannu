#include "kannu/models/chat_list_model.h"

#include <QTimer>

#include "background.h"

namespace kannu::models {

ChatListModel::ChatListModel(Account account, std::shared_ptr<ChatService> service,
                             std::chrono::milliseconds retryInterval, QObject* parent)
    : ViewModel(parent),
      account_(std::move(account)),
      service_(std::move(service)),
      retryInterval_(retryInterval) {}

ChatListModel::~ChatListModel() = default;

void ChatListModel::observe() {
    if (isObserving_) return;
    isObserving_ = true;
    QPointer<QObject> guard(this);
    auto onUpdate = [this, guard](std::vector<Chat> rows) {
        post(guard, [this, rows = std::move(rows)] { install(rows); });
    };
    auto onError = [this, guard](const Error& error) {
        post(guard, [this, error] { fail(error); });
    };
    inBackground(
        this,
        [service = service_, account = account_, onUpdate, onError] {
            return service->chats(account, onUpdate, onError);
        },
        [this](std::unique_ptr<Subscription> feed) { feed_ = std::move(feed); },
        [this](const Error& error) {
            isObserving_ = false;
            // Marmot is still preparing the list after a first start.
            if (error.code() == Error::Code::notReady)
                QTimer::singleShot(retryInterval_, this, &ChatListModel::observe);
            else
                fail(error);
        });
}

void ChatListModel::install(const std::vector<Chat>& rows) {
    std::vector<Chat> chats;
    std::vector<Chat> invitations;
    QVariantMap titles;
    for (const auto& chat : rows) {
        (chat.isInvitation ? invitations : chats).push_back(chat);
        titles.insert(QString::fromStdString(chat.id),
                      QVariantMap{{"titleKind", QVariant::fromValue(
                                                    KannuEnums::TitleKind(int(chat.title.kind)))},
                                  {"titleName", QString::fromStdString(chat.title.name)},
                                  {"titleMemberCount", chat.title.memberCount.value_or(-1)}});
    }
    if (titles != titles_) {
        titles_ = titles;
        emit titlesChanged();
    }
    invitations_.replace(std::move(invitations));
    chats_.replace(std::move(chats));
    if (!isLoaded_) {
        isLoaded_ = true;
        emit isLoadedChanged();
    }
}

void ChatListModel::accept(const QString& groupId) {
    answer(groupId, true);
}

void ChatListModel::decline(const QString& groupId) {
    answer(groupId, false);
}

void ChatListModel::answer(const QString& groupId, bool accept) {
    if (!answering_.isEmpty()) return;
    answering_ = groupId;
    emit answeringChanged();
    auto done = [this] {
        answering_.clear();
        emit answeringChanged();
    };
    inBackground(
        this,
        [service = service_, account = account_, id = groupId.toStdString(), accept] {
            if (accept)
                service->acceptInvitation(id, account);
            else
                service->declineInvitation(id, account);
        },
        done,
        [this, done](const Error& error) {
            done();
            fail(error);
        });
}

}  // namespace kannu::models
