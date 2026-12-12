#include "kannu/configuration.h"

#include <cstdlib>
#include <filesystem>
#include <stdexcept>

namespace kannu {

std::vector<std::string> Configuration::defaultRelays() {
    return {"wss://relay.primal.net"};
}

std::vector<std::string> Configuration::defaultDiscoveryRelays() {
    auto relays = defaultRelays();
    relays.insert(relays.end(), {"wss://relay.damus.io", "wss://nos.lol", "wss://purplepag.es"});
    return relays;
}

std::vector<std::string> Configuration::defaultStunServers() {
    return {"stun:stun.cloudflare.com:3478"};
}

Configuration Configuration::standard(const std::string& testRelay) {
    namespace fs = std::filesystem;
    fs::path data;
    // The XDG Base Directory spec ignores a relative XDG_DATA_HOME.
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg && xdg[0] == '/') {
        data = xdg;
    } else if (const char* home = std::getenv("HOME"); home && home[0] == '/') {
        data = fs::path(home) / ".local" / "share";
    } else {
        throw std::runtime_error("neither XDG_DATA_HOME nor HOME is an absolute path");
    }
    const fs::path kannu = data / "kannu";
    const fs::path root = kannu / (testRelay.empty() ? "marmot" : "marmot-test");
    fs::create_directories(root);
    fs::permissions(kannu, fs::perms::owner_all, fs::perm_options::replace);
    fs::permissions(root, fs::perms::owner_all, fs::perm_options::replace);
    Configuration configuration;
    configuration.rootPath = canonicalPath(root.string());
    if (!testRelay.empty()) {
        configuration.relays = {testRelay};
        configuration.inboxRelays = {testRelay};
        configuration.discoveryRelays = {testRelay};
        configuration.keychainService = std::string(keychainServiceName) + ".test";
        configuration.allowsLoopbackRelays = isOnThisDevice(testRelay);
    }
    return configuration;
}

bool Configuration::isOnThisDevice(const std::string& relay) {
    const auto scheme = relay.find("://");
    if (scheme == std::string::npos) return false;
    const auto start = scheme + 3;
    const auto end = relay.find_first_of(":/?#", start);
    const std::string host = relay.substr(start, end == std::string::npos ? end : end - start);
    return host == "127.0.0.1" || host == "localhost";
}

std::string Configuration::canonicalPath(const std::string& path) {
    char* resolved = realpath(path.c_str(), nullptr);
    if (!resolved) return path;
    std::string result(resolved);
    std::free(resolved);
    return result;
}

}  // namespace kannu
