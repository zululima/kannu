#pragma once

#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "kannu/chat_service.h"
#include "kannu/listeners.h"

namespace kannu::test {

class FakeChatService;

// A group in memory: what one account's service sends reaches every account's event stream, the
// sender's own too, as a relay would deliver it.
class FakeGroupHub {
public:
    void add(const std::shared_ptr<FakeChatService>& service, const std::string& accountId);
    void carry(std::uint64_t kind, const std::string& content, const std::string& groupId,
               const std::string& senderId);

private:
    std::mutex mutex_;
    std::vector<std::pair<std::string, std::weak_ptr<FakeChatService>>> services_;
    int nextId_ = 0;
};

// A chat backend that answers from memory and records what it was asked. The view models call
// it from the thread pool, so every member takes the lock. Made with std::make_shared only: a
// subscription may outlive it, as one of KannuClient's may.
class FakeChatService final : public ChatService,
                              public std::enable_shared_from_this<FakeChatService> {
public:
    struct CreatedGroup {
        std::string name;
        std::vector<Member> members;
    };

    struct SentEvent {
        std::uint64_t kind = 0;
        std::string content;
        std::string groupId;
    };

    void setAccounts(std::vector<Account> accounts);
    void setSetupStates(std::vector<AccountSetupState> states);
    void setPending(std::optional<SignInProgress> pending);
    void setSignInResults(std::vector<SignInProgress> results);
    void setMemberOutcomes(std::vector<MemberOutcome::Status> outcomes);
    void setFailure(std::optional<Error> failure);
    // Thrown by the first calls that open a chat list or a conversation.
    void setNotReadyCount(int count);
    // What a chat list or conversation shows the moment it opens, as Marmot's first snapshot.
    void setChats(std::vector<Chat> chats);
    void setConversation(const std::string& groupId, Conversation conversation);

    void pushChats(const std::vector<Chat>& chats);
    void pushConversation(const Conversation& conversation);
    void pushSignIn(const SignInProgress& progress);
    // Names in lower case; each member's display name is its name capitalised.
    void setMembers(const std::vector<std::string>& names, const std::string& groupId);
    void setHub(std::shared_ptr<FakeGroupHub> hub);
    // Fails sendGroupEvent alone.
    void setSendFailure(std::optional<Error> failure);
    // Hands the event to every group event handler, on the calling thread.
    void pushEvent(const GroupEvent& event);
    int openEventFeeds();
    std::vector<SentEvent> sentEvents();

    int openChatFeeds();
    int openConversationFeeds();
    int openSignInFeeds();
    std::vector<SignInCommand> commands();
    std::vector<std::string> cancelledSignIns();
    std::vector<std::string> sentTexts();
    std::vector<std::string> readMarks();
    std::vector<std::string> accepted();
    std::vector<std::string> declined();
    std::vector<CreatedGroup> createdGroups();
    std::vector<std::vector<Member>> invited();
    int restoredConnectivity();

    void start() override;
    void close() override {}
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

private:
    template <typename Value>
    using Feeds = std::map<int, std::function<void(Value)>>;

    void failIfAsked();
    std::vector<MemberOutcome> outcomes(const std::vector<Member>& members);
    SignInProgress nextSignIn(const SignInProgress& fallback);
    template <typename Value>
    std::unique_ptr<Subscription> feed(Feeds<Value>& feeds, std::function<void(Value)> handler);

    std::recursive_mutex mutex_;
    std::vector<Account> accounts_;
    std::vector<AccountSetupState> setupStates_{AccountSetupState::networkReady};
    std::optional<SignInProgress> pending_;
    std::vector<SignInProgress> signInResults_;
    std::vector<MemberOutcome::Status> memberOutcomes_;
    std::optional<Error> failure_;
    int notReadyCount_ = 0;
    std::optional<std::vector<Chat>> chats_;
    std::map<std::string, Conversation> conversations_;

    int nextFeed_ = 0;
    Feeds<std::vector<Chat>> chatFeeds_;
    Feeds<Conversation> conversationFeeds_;
    Feeds<SignInProgress> signInFeeds_;

    std::vector<SignInCommand> commands_;
    std::vector<std::string> cancelledSignIns_;
    std::vector<std::string> sentTexts_;
    std::vector<std::string> readMarks_;
    std::vector<std::string> accepted_;
    std::vector<std::string> declined_;
    std::vector<CreatedGroup> createdGroups_;
    std::vector<std::vector<Member>> invited_;
    int restoredConnectivity_ = 0;
    std::map<std::string, std::vector<GroupMember>> groupMembers_;
    std::vector<SentEvent> sentEvents_;
    std::shared_ptr<FakeGroupHub> hub_;
    std::optional<Error> sendFailure_;
    std::shared_ptr<Listeners<GroupEvent>> eventFeeds_ = std::make_shared<Listeners<GroupEvent>>();
};

Account testAccount(const std::string& name);
Chat testChat(const std::string& id, bool invitation = false);
ChatMessage testMessage(const std::string& id, MessageContent content = std::string("hello"));
Conversation testConversation(std::vector<ChatMessage> messages = {}, bool canSend = true);
SignInProgress testSignIn(std::uint64_t revision = 1, bool ready = false,
                          std::vector<SignInProgress::Step> steps = {});

}  // namespace kannu::test
