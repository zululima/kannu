#include <gtest/gtest.h>

#include <filesystem>

#include "kannu/kannu_client.h"
#include "memory_secret_store.h"
#include "nsec.h"
#include "temporary_folder.h"

// Each test opens Marmot C's real runtime on a temporary root and never starts it, so nothing
// dials a relay. The keys of the NIP-19 example: a public key, never a secret one.
namespace kannu {
namespace {

constexpr const char* exampleHex =
    "3bf0c63fcb93463407af97a5e5ee64fa883d107ef9e558472c4eb9aaaefa459d";
constexpr const char* exampleNpub =
    "npub180cvv07tjdrrgpa0j7j7tmnyl2yr6yr7l8j4s3evf6u64th6gkwsyjh6w6";

void expectError(Error::Code code, const std::function<void()>& body) {
    try {
        body();
        ADD_FAILURE() << "no error";
    } catch (const Error& error) {
        EXPECT_EQ(error.code(), code) << error.what();
    }
}

TEST(KannuClient, opensWithNoAccountsAndLeavesTheStoreEmpty) {
    test::TemporaryFolder folder;
    auto store = std::make_shared<test::MemorySecretStore>();
    KannuClient client(folder.configuration("alice"), store);
    EXPECT_TRUE(client.accounts().empty());
    EXPECT_EQ(store->count(), 0u);
    client.close();
    client.close();
}

TEST(KannuClient, resolvesKeysAndRefusesAnythingElse) {
    test::TemporaryFolder folder;
    KannuClient client(folder.configuration("alice"), std::make_shared<test::MemorySecretStore>());
    EXPECT_EQ(client.resolveMember(exampleHex), (Member{exampleHex, exampleNpub}));
    EXPECT_EQ(client.resolveMember(exampleNpub), (Member{exampleHex, exampleNpub}));
    EXPECT_EQ(client.resolveMember(std::string(" nostr:") + exampleNpub + "\n"),
              (Member{exampleHex, exampleNpub}));
    expectError(Error::Code::invalidMemberReference, [&] { client.resolveMember("not a key"); });
    expectError(Error::Code::invalidMemberReference, [&] { client.resolveMember("  "); });
}

TEST(KannuClient, aSecondClientOnTheSameRootIsRefused) {
    test::TemporaryFolder folder;
    const Configuration configuration = folder.configuration("alice");
    KannuClient first(configuration, std::make_shared<test::MemorySecretStore>());
    expectError(Error::Code::storageBusy, [&] {
        KannuClient second(configuration, std::make_shared<test::MemorySecretStore>());
    });
}

TEST(KannuClient, aRootReachedThroughALinkIsRefused) {
    test::TemporaryFolder folder;
    Configuration configuration = folder.configuration("real");
    std::filesystem::create_directory_symlink(configuration.rootPath, folder.path() / "link");
    configuration.rootPath = (folder.path() / "link").string();
    EXPECT_THROW(KannuClient(configuration, std::make_shared<test::MemorySecretStore>()), Error);
}

TEST(KannuClient, signingInTakesASecretKeyOnly) {
    test::TemporaryFolder folder;
    auto store = std::make_shared<test::MemorySecretStore>();
    KannuClient client(folder.configuration("alice"), store);
    expectError(Error::Code::invalidSecretKey, [&] { client.beginSignIn(exampleNpub); });
    expectError(Error::Code::invalidSecretKey, [&] { client.beginSignIn(exampleHex); });
    expectError(Error::Code::invalidSecretKey, [&] { client.beginSignIn("nsec1notakey"); });
    EXPECT_TRUE(client.accounts().empty());
    EXPECT_EQ(store->count(), 0u);
}

TEST(KannuClient, theNsecOfTheNip19ExampleKeyIsWhatTheSpecGives) {
    EXPECT_EQ(test::nsec("67dea2ed018072d675f5415ecfaed7d2597555e202d85b3d65ea4e58d2d92ffa"),
              "nsec1vl029mgpspedva04g90vltkh6fvh240zqtv9k0t9af8935ke9laqsnlfe5");
}

TEST(KannuClient, aCancelledSignInLeavesNoAccountAndNoKey) {
    test::TemporaryFolder folder;
    auto store = std::make_shared<test::MemorySecretStore>();
    KannuClient client(folder.configuration("alice"), store);
    const SignInProgress begun = client.beginSignIn(test::nsec(test::randomSecretKeyHex()));
    EXPECT_EQ(begun.accountId.size(), 64u);
    EXPECT_FALSE(begun.isReady);
    const auto pending = client.pendingSignIn(begun.accountId);
    ASSERT_TRUE(pending);
    EXPECT_EQ(pending->accountId, begun.accountId);
    client.cancelSignIn(begun.accountId);
    EXPECT_TRUE(client.accounts().empty());
    EXPECT_EQ(store->count(), 0u);
}

TEST(KannuClient, aSubscriptionMayOutliveItsClient) {
    test::TemporaryFolder folder;
    std::unique_ptr<Subscription> events;
    {
        KannuClient client(folder.configuration("alice"),
                           std::make_shared<test::MemorySecretStore>());
        events = client.groupEvents([](const GroupEvent&) {});
    }
    events.reset();
}

}  // namespace
}  // namespace kannu
