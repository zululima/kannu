#include <gtest/gtest.h>

#include "eventually.h"
#include "fake_chat_service.h"
#include "kannu/models/group_models.h"

namespace kannu::models {
namespace {

using test::eventually;
using test::FakeChatService;
using Problem = KannuEnums::MemberProblem;

// Calls MemberEntry::add and waits for its answer.
bool add(MemberEntry& entry) {
    std::optional<bool> answer;
    entry.add([&](bool added) { answer = added; });
    EXPECT_TRUE(eventually([&] { return answer.has_value(); }));
    return answer.value_or(false);
}

std::vector<std::string> memberIds(const std::vector<Member>& members) {
    std::vector<std::string> ids;
    for (const auto& member : members) ids.push_back(member.id);
    return ids;
}

TEST(GroupModels, aKeyIsAddedOnceAndNeverYourOwn) {
    MemberEntry entry(test::testAccount("me"), std::make_shared<FakeChatService>());
    entry.setReference("hello");
    EXPECT_FALSE(add(entry));
    EXPECT_EQ(entry.problem(), Problem::NotAKey);
    entry.setReference("npub1me");
    EXPECT_FALSE(add(entry));
    EXPECT_EQ(entry.problem(), Problem::IsYourself);
    entry.setReference(" npub1bob ");
    EXPECT_TRUE(add(entry));
    EXPECT_TRUE(entry.reference().isEmpty());
    EXPECT_EQ(entry.problem(), Problem::None);
    entry.setReference("npub1bob");
    EXPECT_FALSE(add(entry));
    EXPECT_EQ(entry.problem(), Problem::AlreadyListed);
    EXPECT_EQ(memberIds(entry.memberList()), std::vector<std::string>{"bob"});
    entry.remove("bob");
    EXPECT_TRUE(entry.memberList().empty());
}

TEST(GroupModels, creatingAGroupAddsTheKeyStillInTheField) {
    auto service = std::make_shared<FakeChatService>();
    NewGroupModel model(test::testAccount("me"), service);
    EXPECT_FALSE(model.canCreate());
    model.setName(" Sauna ");
    model.entry()->setReference("npub1bob");
    model.create();
    ASSERT_TRUE(eventually([&] { return !model.createdGroupId().isEmpty(); }));
    const auto created = service->createdGroups();
    ASSERT_EQ(created.size(), 1u);
    EXPECT_EQ(created[0].name, "Sauna");
    EXPECT_EQ(memberIds(created[0].members), std::vector<std::string>{"bob"});
    EXPECT_EQ(model.createdGroupId(), "group-1");
    EXPECT_TRUE(model.notAdded().isEmpty());
    EXPECT_TRUE(model.isDone());
}

TEST(GroupModels, aTypoInTheFieldStopsTheCreation) {
    auto service = std::make_shared<FakeChatService>();
    NewGroupModel model(test::testAccount("me"), service);
    model.setName("Sauna");
    model.entry()->setReference("bob");
    model.create();
    ASSERT_TRUE(eventually([&] { return model.entry()->problem() == Problem::NotAKey; }));
    EXPECT_TRUE(eventually([&] { return !model.isCreating(); }));
    EXPECT_TRUE(service->createdGroups().empty());
}

TEST(GroupModels, noGroupIsCreatedWhenNobodyNamedCanBeAdded) {
    auto service = std::make_shared<FakeChatService>();
    service->setMemberOutcomes({MemberOutcome::Status::notReachable});
    NewGroupModel model(test::testAccount("me"), service);
    model.setName("Sauna");
    model.entry()->setReference("npub1bob");
    model.create();
    ASSERT_TRUE(eventually([&] { return !model.notAdded().isEmpty(); }));
    EXPECT_TRUE(model.createdGroupId().isEmpty());
    EXPECT_FALSE(model.isDone());
    const QVariantMap outcome = model.notAdded().at(0).toMap();
    EXPECT_EQ(outcome["memberId"].toString(), "bob");
    EXPECT_EQ(outcome["npub"].toString(), "npub1bob");
    EXPECT_EQ(outcome["status"].value<KannuEnums::OutcomeStatus>(),
              KannuEnums::OutcomeStatus::NotReachable);
}

TEST(GroupModels, anInvitationReportsWhoCouldNotBeAdded) {
    auto service = std::make_shared<FakeChatService>();
    service->setMemberOutcomes({MemberOutcome::Status::added, MemberOutcome::Status::needsAppUpdate});
    InviteModel model(test::testAccount("me"), "g1", service);
    EXPECT_FALSE(model.canInvite());
    model.entry()->setReference("npub1bob");
    EXPECT_TRUE(add(*model.entry()));
    model.entry()->setReference("npub1carol");
    model.invite();
    ASSERT_TRUE(eventually([&] { return !model.notAdded().isEmpty(); }));
    ASSERT_EQ(service->invited().size(), 1u);
    EXPECT_EQ(memberIds(service->invited()[0]), (std::vector<std::string>{"bob", "carol"}));
    const QVariantMap outcome = model.notAdded().at(0).toMap();
    EXPECT_EQ(outcome["memberId"].toString(), "carol");
    EXPECT_EQ(outcome["status"].value<KannuEnums::OutcomeStatus>(),
              KannuEnums::OutcomeStatus::NeedsAppUpdate);
    EXPECT_FALSE(model.isDone());
}

}  // namespace
}  // namespace kannu::models
