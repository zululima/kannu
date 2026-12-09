#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "kannu/models.h"

namespace kannu {

// Updates flow while it lives. Destroying it stops them and waits for a handler that runs, so a
// handler never destroys its own subscription.
class Subscription {
public:
    virtual ~Subscription() = default;
};

using ErrorHandler = std::function<void(const Error&)>;

// Everything the app asks of the chat backend; KannuClient is the one that talks to Marmot C.
// Every call blocks until Marmot C answers, so the app makes them off its UI thread, and
// handlers run on threads of the service's own.
class ChatService {
public:
    virtual ~ChatService() = default;

    virtual void start() = 0;
    virtual void close() = 0;
    // Tells Marmot the network is usable again, so sends waiting on a retry go out now.
    virtual void connectivityRestored() = 0;

    virtual std::vector<Account> accounts() = 0;
    virtual Account createAccount() = 0;
    virtual AccountSetupState setupState(const Account& account) = 0;

    // Takes an nsec only: Marmot would open a read-only account for an npub.
    virtual SignInProgress beginSignIn(const std::string& secretKey) = 0;
    // The unfinished sign-in of an account, or empty when it has none.
    virtual std::optional<SignInProgress> pendingSignIn(const std::string& accountId) = 0;
    virtual std::unique_ptr<Subscription> signInUpdates(
        const std::string& accountId, std::function<void(SignInProgress)> onUpdate,
        ErrorHandler onError) = 0;
    // Runs the checks until they finish or need the user.
    virtual SignInProgress continueSignIn(const std::string& accountId) = 0;
    virtual SignInProgress performSignIn(const SignInCommand& command,
                                         const SignInProgress& progress) = 0;
    // Leaves nothing of the key on the device.
    virtual void cancelSignIn(const std::string& accountId) = 0;

    // Reads an npub, a hex key, an nprofile or a nostr: link.
    virtual Member resolveMember(const std::string& reference) = 0;
    virtual GroupCreation createGroup(const std::string& name, const std::vector<Member>& members,
                                      const Account& account) = 0;
    virtual std::vector<MemberOutcome> invite(const std::vector<Member>& members,
                                              const std::string& groupId,
                                              const Account& account) = 0;
    virtual void acceptInvitation(const std::string& groupId, const Account& account) = 0;
    virtual void declineInvitation(const std::string& groupId, const Account& account) = 0;
    // The accounts in the group now, each once however many devices it has there.
    virtual std::vector<GroupMember> members(const std::string& groupId,
                                             const Account& account) = 0;

    virtual std::unique_ptr<Subscription> chats(const Account& account,
                                                std::function<void(std::vector<Chat>)> onUpdate,
                                                ErrorHandler onError) = 0;
    virtual std::unique_ptr<Subscription> conversation(
        const std::string& groupId, const Account& account,
        std::function<void(Conversation)> onUpdate, ErrorHandler onError) = 0;
    virtual void sendText(const std::string& text, const std::string& groupId,
                          const Account& account) = 0;
    virtual void markRead(const std::string& messageId, const std::string& groupId,
                          const Account& account) = 0;

    // Sends an app-defined event to the group, encrypted like any message. The voice room's
    // events and location updates go through here.
    virtual void sendGroupEvent(std::uint64_t kind, const std::string& content,
                                const std::vector<std::vector<std::string>>& tags,
                                const std::string& groupId, const Account& account) = 0;
    // Every group event of every account on this device, from the moment of the call.
    virtual std::unique_ptr<Subscription> groupEvents(
        std::function<void(const GroupEvent&)> onEvent) = 0;
};

}  // namespace kannu
