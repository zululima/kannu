#pragma once

#include <memory>
#include <optional>
#include <string>

#include "kannu/chat_service.h"
#include "kannu/configuration.h"

namespace kannu {

// Where Marmot keeps account keys in place of the desktop's keyring. Marmot calls it from its
// own threads, at times concurrently. A call must not throw for a missing key: loadSecret
// answers it with std::nullopt.
class SecretStore {
public:
    virtual ~SecretStore() = default;
    virtual bool hasSecretForLabel(const std::string& label) = 0;
    virtual bool hasSecretForAccountId(const std::string& accountIdHex) = 0;
    virtual void writeSecret(const std::string& label, const std::string& accountIdHex,
                             const std::string& secretKeyHex) = 0;
    virtual std::optional<std::string> loadSecret(const std::string& label,
                                                  const std::string& accountIdHex) = 0;
    virtual void removeSecret(const std::string& label, const std::string& accountIdHex) = 0;
};

// The one object that talks to Marmot C: accounts, groups, sending, and the single stream of
// incoming group events.
class KannuClient final : public ChatService {
public:
    // secretStore replaces the desktop's keyring. Only tests pass one.
    explicit KannuClient(Configuration configuration,
                         std::shared_ptr<SecretStore> secretStore = nullptr);
    ~KannuClient() override;

    KannuClient(const KannuClient&) = delete;
    KannuClient& operator=(const KannuClient&) = delete;

    // Receives what Marmot answered each group event sent, each group's joins and state
    // changes, and Marmot's own faults. Never the text of a message.
    void setLog(std::function<void(const std::string&)> log);

    void start() override;
    void close() override;
    void connectivityRestored() override;

    std::vector<Account> accounts() override;
    Account createAccount() override;
    AccountSetupState setupState(const Account& account) override;

    SignInProgress beginSignIn(const std::string& secretKey) override;
    std::optional<SignInProgress> pendingSignIn(const std::string& accountId) override;
    std::unique_ptr<Subscription> signInUpdates(const std::string& accountId,
                                                std::function<void(SignInProgress)> onUpdate,
                                                ErrorHandler onError) override;
    SignInProgress continueSignIn(const std::string& accountId) override;
    SignInProgress performSignIn(const SignInCommand& command,
                                 const SignInProgress& progress) override;
    void cancelSignIn(const std::string& accountId) override;

    Member resolveMember(const std::string& reference) override;
    GroupCreation createGroup(const std::string& name, const std::vector<Member>& members,
                              const Account& account) override;
    std::vector<MemberOutcome> invite(const std::vector<Member>& members,
                                      const std::string& groupId,
                                      const Account& account) override;
    void acceptInvitation(const std::string& groupId, const Account& account) override;
    void declineInvitation(const std::string& groupId, const Account& account) override;
    std::vector<GroupMember> members(const std::string& groupId, const Account& account) override;

    std::unique_ptr<Subscription> chats(const Account& account,
                                        std::function<void(std::vector<Chat>)> onUpdate,
                                        ErrorHandler onError) override;
    std::unique_ptr<Subscription> conversation(const std::string& groupId, const Account& account,
                                               std::function<void(Conversation)> onUpdate,
                                               ErrorHandler onError) override;
    void sendText(const std::string& text, const std::string& groupId,
                  const Account& account) override;
    void markRead(const std::string& messageId, const std::string& groupId,
                  const Account& account) override;

    void sendGroupEvent(std::uint64_t kind, const std::string& content,
                        const std::vector<std::vector<std::string>>& tags,
                        const std::string& groupId, const Account& account) override;
    std::unique_ptr<Subscription> groupEvents(
        std::function<void(const GroupEvent&)> onEvent) override;

    struct Runtime;

private:
    Account account(const std::string& label, const std::string& id) const;

    Configuration configuration_;
    std::shared_ptr<Runtime> runtime_;
};

}  // namespace kannu
