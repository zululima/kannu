#pragma once

#include <map>
#include <mutex>
#include <utility>

#include "kannu/kannu_client.h"

namespace kannu::test {

// Keeps account keys in memory, so no test touches the desktop's keyring. Marmot calls it from
// its own threads, hence the lock.
class MemorySecretStore final : public SecretStore {
public:
    std::size_t count() {
        std::lock_guard lock(mutex_);
        return secrets_.size();
    }

    // The secret key in hex that Marmot stored for an account.
    std::optional<std::string> secretKeyHex(const std::string& accountIdHex) {
        std::lock_guard lock(mutex_);
        auto found = secrets_.find(accountIdHex);
        if (found == secrets_.end()) return std::nullopt;
        return found->second.second;
    }

    bool hasSecretForLabel(const std::string& label) override {
        std::lock_guard lock(mutex_);
        for (const auto& [id, secret] : secrets_)
            if (secret.first == label) return true;
        return false;
    }

    bool hasSecretForAccountId(const std::string& accountIdHex) override {
        std::lock_guard lock(mutex_);
        return secrets_.contains(accountIdHex);
    }

    void writeSecret(const std::string& label, const std::string& accountIdHex,
                     const std::string& secretKeyHex) override {
        std::lock_guard lock(mutex_);
        secrets_[accountIdHex] = {label, secretKeyHex};
    }

    std::optional<std::string> loadSecret(const std::string& label,
                                          const std::string& accountIdHex) override {
        std::lock_guard lock(mutex_);
        auto found = secrets_.find(accountIdHex);
        if (found == secrets_.end() || found->second.first != label) return std::nullopt;
        return found->second.second;
    }

    void removeSecret(const std::string&, const std::string& accountIdHex) override {
        std::lock_guard lock(mutex_);
        secrets_.erase(accountIdHex);
    }

private:
    std::mutex mutex_;
    std::map<std::string, std::pair<std::string, std::string>> secrets_;
};

}  // namespace kannu::test
