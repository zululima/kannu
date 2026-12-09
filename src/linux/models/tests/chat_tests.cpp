#include <gtest/gtest.h>

#include "eventually.h"
#include "fake_chat_service.h"
#include "kannu/models/chat_list_model.h"
#include "kannu/models/conversation_model.h"

namespace kannu::models {
namespace {

using test::eventually;
using test::FakeChatService;
using namespace std::chrono_literals;

std::vector<std::string> ids(const ChatRows& rows) {
    std::vector<std::string> result;
    for (const auto& chat : rows.rows()) result.push_back(chat.id);
    return result;
}

TEST(ChatListModel, invitationsAreKeptApartFromChats) {
    auto service = std::make_shared<FakeChatService>();
    ChatListModel model(test::testAccount("me"), service, 5ms);
    model.observe();
    ASSERT_TRUE(eventually([&] { return service->openChatFeeds() == 1; }));
    service->pushChats({test::testChat("a"), test::testChat("b", true), test::testChat("c")});
    ASSERT_TRUE(eventually([&] { return model.isLoaded(); }));
    EXPECT_EQ(ids(model.chatRows()), (std::vector<std::string>{"a", "c"}));
    EXPECT_EQ(ids(model.invitationRows()), std::vector<std::string>{"b"});
    const QModelIndex first = model.chats()->index(0);
    EXPECT_EQ(first.data(ChatRows::ChatId).toString(), "a");
    EXPECT_EQ(first.data(ChatRows::TitleKind).value<KannuEnums::TitleKind>(),
              KannuEnums::TitleKind::Named);
}

TEST(ChatListModel, aListMarmotIsStillPreparingIsTriedAgain) {
    auto service = std::make_shared<FakeChatService>();
    service->setNotReadyCount(2);
    ChatListModel model(test::testAccount("me"), service, 5ms);
    model.observe();
    ASSERT_TRUE(eventually([&] { return service->openChatFeeds() == 1; }));
    EXPECT_EQ(model.error(), KannuEnums::ErrorCode::None);
}

TEST(ChatListModel, acceptingAndDecliningReachTheService) {
    auto service = std::make_shared<FakeChatService>();
    ChatListModel model(test::testAccount("me"), service);
    model.accept("g1");
    ASSERT_TRUE(eventually([&] { return model.answering().isEmpty(); }));
    model.decline("g2");
    ASSERT_TRUE(eventually([&] { return model.answering().isEmpty(); }));
    EXPECT_EQ(service->accepted(), std::vector<std::string>{"g1"});
    EXPECT_EQ(service->declined(), std::vector<std::string>{"g2"});
}

TEST(ChatListModel, aRefusedAnswerIsShown) {
    auto service = std::make_shared<FakeChatService>();
    service->setFailure(Error(Error::Code::other, "no"));
    ChatListModel model(test::testAccount("me"), service);
    model.accept("g1");
    ASSERT_TRUE(eventually([&] { return model.error() != KannuEnums::ErrorCode::None; }));
    EXPECT_EQ(model.error(), KannuEnums::ErrorCode::Other);
    EXPECT_EQ(model.errorDetail(), "no");
    EXPECT_TRUE(model.answering().isEmpty());
}

TEST(ChatListModel, aNewChatKeepsTheRowsBeforeIt) {
    auto service = std::make_shared<FakeChatService>();
    ChatListModel model(test::testAccount("me"), service, 5ms);
    model.observe();
    ASSERT_TRUE(eventually([&] { return service->openChatFeeds() == 1; }));
    service->pushChats({test::testChat("a")});
    ASSERT_TRUE(eventually([&] { return model.isLoaded(); }));
    int resets = 0;
    int inserted = 0;
    QObject::connect(model.chats(), &QAbstractItemModel::modelReset, [&] { ++resets; });
    QObject::connect(model.chats(), &QAbstractItemModel::rowsInserted,
                     [&](const QModelIndex&, int first, int last) { inserted += last - first + 1; });
    service->pushChats({test::testChat("a"), test::testChat("b")});
    ASSERT_TRUE(eventually([&] { return model.chats()->count() == 2; }));
    EXPECT_EQ(resets, 0);
    EXPECT_EQ(inserted, 1);
}

std::unique_ptr<ConversationModel> conversation(std::shared_ptr<FakeChatService> service) {
    return std::make_unique<ConversationModel>(test::testAccount("me"), "g1", service, 5ms);
}

TEST(ConversationModel, sendingTrimsTheDraftAndClearsIt) {
    auto service = std::make_shared<FakeChatService>();
    auto model = conversation(service);
    model->observe();
    ASSERT_TRUE(eventually([&] { return service->openConversationFeeds() == 1; }));
    service->pushConversation(test::testConversation());
    ASSERT_TRUE(eventually([&] { return model->isLoaded(); }));
    model->setDraft("  moi  \n");
    EXPECT_TRUE(model->canSend());
    model->send();
    EXPECT_TRUE(eventually([&] { return service->sentTexts() == std::vector<std::string>{"moi"}; }));
    EXPECT_TRUE(model->draft().isEmpty());
}

TEST(ConversationModel, nothingIsSentBeforeMarmotAllowsIt) {
    auto service = std::make_shared<FakeChatService>();
    auto model = conversation(service);
    model->observe();
    ASSERT_TRUE(eventually([&] { return service->openConversationFeeds() == 1; }));
    service->pushConversation(test::testConversation({}, false));
    ASSERT_TRUE(eventually([&] { return model->isLoaded(); }));
    model->setDraft("moi");
    EXPECT_FALSE(model->canSend());
    model->send();
    QCoreApplication::processEvents();
    EXPECT_TRUE(service->sentTexts().empty());
    EXPECT_EQ(model->draft(), "moi");
}

TEST(ConversationModel, aFailedSendPutsTheTextBack) {
    auto service = std::make_shared<FakeChatService>();
    auto model = conversation(service);
    model->observe();
    ASSERT_TRUE(eventually([&] { return service->openConversationFeeds() == 1; }));
    service->pushConversation(test::testConversation());
    ASSERT_TRUE(eventually([&] { return model->isLoaded(); }));
    service->setFailure(Error(Error::Code::other, "offline"));
    model->setDraft("moi");
    model->send();
    ASSERT_TRUE(eventually([&] { return model->error() != KannuEnums::ErrorCode::None; }));
    EXPECT_EQ(model->draft(), "moi");
    EXPECT_EQ(model->errorDetail(), "offline");
}

TEST(ConversationModel, onlyTheNewestTextMessageMovesTheReadMarker) {
    auto service = std::make_shared<FakeChatService>();
    auto model = conversation(service);
    model->observe();
    ASSERT_TRUE(eventually([&] { return service->openConversationFeeds() == 1; }));
    service->pushConversation(
        test::testConversation({test::testMessage("m1"), test::testMessage("m2")}));
    ASSERT_TRUE(eventually([&] { return model->messages()->count() == 2; }));
    model->appeared("m1");
    model->appeared("m2");
    model->appeared("m2");
    EXPECT_TRUE(eventually([&] { return service->readMarks() == std::vector<std::string>{"m2"}; }));
    QCoreApplication::processEvents();
    EXPECT_EQ(service->readMarks().size(), 1u);
}

TEST(ConversationModel, aConversationOpensWithMarmotsFirstSnapshot) {
    auto service = std::make_shared<FakeChatService>();
    Conversation shown = test::testConversation({test::testMessage("m1")});
    shown.title = {ChatTitle::Kind::unnamedGroup, {}, 3};
    service->setConversation("g1", shown);
    auto model = conversation(service);
    model->observe();
    ASSERT_TRUE(eventually([&] { return model->isLoaded(); }));
    EXPECT_EQ(model->titleKind(), KannuEnums::TitleKind::UnnamedGroup);
    EXPECT_EQ(model->titleMemberCount(), 3);
    const QModelIndex row = model->messages()->index(0);
    EXPECT_EQ(row.data(MessageRows::Text).toString(), "hello");
    EXPECT_EQ(row.data(MessageRows::Delivery).value<KannuEnums::Delivery>(),
              KannuEnums::Delivery::None);
}

}  // namespace
}  // namespace kannu::models
