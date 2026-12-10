#pragma once

#include <string>
#include <vector>

namespace kannu {

struct Configuration {
    // Most public relays do not carry an invitation from one account to another. Add one here
    // only after the relay test passed on it alone; src/docs/design.md lists the ones tried.
    static std::vector<std::string> defaultRelays();
    static std::vector<std::string> defaultDiscoveryRelays();
    // Where a device in a voice room learns the address its router shows the internet.
    static std::vector<std::string> defaultStunServers();
    // Changing it strands the keys of an existing install.
    static constexpr const char* keychainServiceName = "app.kannu";

    // Marmot C keeps every account's database under this directory and locks it for one process.
    std::string rootPath;
    // The relays a new account declares for itself, and the runtime's defaults.
    std::vector<std::string> relays = defaultRelays();
    // Where an invitation to an account is sent. Declared separately as its inbox list.
    std::vector<std::string> inboxRelays = defaultRelays();
    // Where signing in looks for an existing account's relay lists and profile.
    std::vector<std::string> discoveryRelays = defaultDiscoveryRelays();
    // The keyring service account keys are stored under when no SecretStore is given.
    std::string keychainService = keychainServiceName;

    // The storage root under $XDG_DATA_HOME, created with mode 700.
    static Configuration standard();

    // Marmot refuses a root with a link anywhere in its path.
    static std::string canonicalPath(const std::string& path);
};

}  // namespace kannu
