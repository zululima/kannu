#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>

#include "kannu/configuration.h"
#include "temporary_folder.h"

namespace kannu {
namespace {

namespace fs = std::filesystem;

class ScopedEnvironment {
public:
    ScopedEnvironment(const char* name, const std::string& value) : name_(name) {
        if (const char* old = std::getenv(name)) old_ = old;
        setenv(name, value.c_str(), 1);
    }
    ~ScopedEnvironment() {
        if (old_) setenv(name_, old_->c_str(), 1);
        else unsetenv(name_);
    }

private:
    const char* name_;
    std::optional<std::string> old_;
};

TEST(Configuration, defaultsMatchTheAppleApp) {
    const Configuration configuration;
    EXPECT_EQ(configuration.relays, std::vector<std::string>{"wss://relay.primal.net"});
    EXPECT_EQ(configuration.inboxRelays, configuration.relays);
    EXPECT_EQ(configuration.discoveryRelays,
              (std::vector<std::string>{"wss://relay.primal.net", "wss://relay.damus.io",
                                        "wss://nos.lol", "wss://purplepag.es"}));
    EXPECT_EQ(configuration.keychainService, "app.kannu");
}

TEST(Configuration, aStorageRootHasNoLinkInItsPath) {
    test::TemporaryFolder folder;
    fs::create_directory(folder.path() / "real");
    fs::create_directory_symlink(folder.path() / "real", folder.path() / "link");
    EXPECT_EQ(Configuration::canonicalPath((folder.path() / "link").string()),
              (folder.path() / "real").string());
}

TEST(Configuration, theStandardRootIsPrivateUnderXdgDataHome) {
    test::TemporaryFolder folder;
    fs::create_directory(folder.path() / "real");
    fs::create_directory_symlink(folder.path() / "real", folder.path() / "data");
    ScopedEnvironment data("XDG_DATA_HOME", (folder.path() / "data").string());

    const Configuration configuration = Configuration::standard();
    EXPECT_EQ(configuration.rootPath, (folder.path() / "real" / "kannu" / "marmot").string());
    EXPECT_EQ(fs::status(configuration.rootPath).permissions() & fs::perms::all,
              fs::perms::owner_all);
    EXPECT_EQ(fs::status(folder.path() / "real" / "kannu").permissions() & fs::perms::all,
              fs::perms::owner_all);
}

TEST(Configuration, aRelativeXdgDataHomeIsIgnored) {
    test::TemporaryFolder folder;
    ScopedEnvironment data("XDG_DATA_HOME", "relative/data");
    ScopedEnvironment home("HOME", folder.path().string());
    EXPECT_EQ(Configuration::standard().rootPath,
              (folder.path() / ".local" / "share" / "kannu" / "marmot").string());
}

}  // namespace
}  // namespace kannu
