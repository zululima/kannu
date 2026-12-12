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
    // Marmot refuses a relay on the device itself, and any relay without TLS. This lets
    // ws://127.0.0.1 and ws://localhost through, for a test relay on the same machine. A relay
    // at any other address still needs wss:// and a name, never a private address.
    bool allowsLoopbackRelays = false;

    // The storage root under $XDG_DATA_HOME, created with mode 700. With a test relay the app
    // uses that relay alone, and a storage root and keyring service of their own, so the
    // accounts of its normal runs stay as they are.
    static Configuration standard(const std::string& testRelay = {});

    static bool isOnThisDevice(const std::string& relay);

    // Marmot refuses a root with a link anywhere in its path.
    static std::string canonicalPath(const std::string& path);
};

}  // namespace kannu
