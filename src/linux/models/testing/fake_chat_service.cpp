#include "fake_chat_service.h"

#include <algorithm>
#include <cctype>

namespace kannu::test {

namespace {

class FeedSubscription final : public Subscription {
public:
    explicit FeedSubscription(std::function<void()> end) : end_(std::move(end)) {}
    ~FeedSubscription() override { end_(); }

private:
    std::function<void()> end_;
};

std::string trimmed(const std::string& text) {
    auto isSpace = [](unsigned char c) { return std::isspace(c) != 0; };
    auto begin = std::find_if_not(text.begin(), text.end(), isSpace);
    auto end = std::find_if_not(text.rbegin(), text.rend(), isSpace).base();
    return begin < end ? std::string(begin, end) : std::string();
}

}  // namespace

void FakeChatService::setAccounts(std::vector<Account> accounts) {
    std::lock_guard lock(mutex_);
    accounts_ = std::move(accounts);
}

void FakeChatService::setSetupStates(std::vector<AccountSetupState> states) {
    std::lock_guard lock(mutex_);
    setupStates_ = std::move(states);
}

void FakeChatService::setPending(std::optional<SignInProgress> pending) {
    std::lock_guard lock(mutex_);
    pending_ = std::move(pending);
}

void FakeChatService::setSignInResults(std::vector<SignInProgress> results) {
    std::lock_guard lock(mutex_);
    signInResults_ = std::move(results);
}

void FakeChatService::setMemberOutcomes(std::vector<MemberOutcome::Status> outcomes) {
    std::lock_guard lock(mutex_);
    memberOutcomes_ = std::move(outcomes);
}

void FakeChatService::setFailure(std::optional<Error> failure) {
    std::lock_guard lock(mutex_);
    failure_ = std::move(failure);
}

void FakeChatService::setNotReadyCount(int count) {
    std::lock_guard lock(mutex_);
    notReadyCount_ = count;
}

void FakeChatService::setChats(std::vector<Chat> chats) {
    std::lock_guard lock(mutex_);
    chats_ = std::move(chats);
}

void FakeChatService::setConversation(const std::string& groupId, Conversation conversation) {
    std::lock_guard lock(mutex_);
    conversations_[groupId] = std::move(conversation);
}

void FakeChatService::pushChats(const std::vector<Chat>& chats) {
    std::lock_guard lock(mutex_);
    for (auto& [id, handler] : chatFeeds_) handler(chats);
}

void FakeChatService::pushConversation(const Conversation& conversation) {
    std::lock_guard lock(mutex_);
    for (auto& [id, handler] : conversationFeeds_) handler(conversation);
}

void FakeChatService::pushSignIn(const SignInProgress& progress) {
    std::lock_guard lock(mutex_);
    for (auto& [id, handler] : signInFeeds_) handler(progress);
}

int FakeChatService::openChatFeeds() {
    std::lock_guard lock(mutex_);
    return int(chatFeeds_.size());
}

int FakeChatService::openConversationFeeds() {
    std::lock_guard lock(mutex_);
    return int(conversationFeeds_.size());
}

int FakeChatService::openSignInFeeds() {
    std::lock_guard lock(mutex_);
    return int(signInFeeds_.size());
}

std::vector<SignInCommand> FakeChatService::commands() {
    std::lock_guard lock(mutex_);
    return commands_;
}

std::vector<std::string> FakeChatService::cancelledSignIns() {
    std::lock_guard lock(mutex_);
    return cancelledSignIns_;
}

std::vector<std::string> FakeChatService::sentTexts() {
    std::lock_guard lock(mutex_);
    return sentTexts_;
}

std::vector<std::string> FakeChatService::readMarks() {
    std::lock_guard lock(mutex_);
    return readMarks_;
}

std::vector<std::string> FakeChatService::accepted() {
    std::lock_guard lock(mutex_);
    return accepted_;
}

std::vector<std::string> FakeChatService::declined() {
    std::lock_guard lock(mutex_);
    return declined_;
}

std::vector<FakeChatService::CreatedGroup> FakeChatService::createdGroups() {
    std::lock_guard lock(mutex_);
    return createdGroups_;
}

std::vector<std::vector<Member>> FakeChatService::invited() {
    std::lock_guard lock(mutex_);
    return invited_;
}

int FakeChatService::restoredConnectivity() {
    std::lock_guard lock(mutex_);
    return restoredConnectivity_;
}

void FakeChatService::failIfAsked() {
    if (failure_) throw *failure_;
}

void FakeChatService::start() {
    std::lock_guard lock(mutex_);
    failIfAsked();
}

void FakeChatService::connectivityRestored() {
    std::lock_guard lock(mutex_);
    ++restoredConnectivity_;
}

std::vector<Account> FakeChatService::accounts() {
    std::lock_guard lock(mutex_);
    return accounts_;
}

Account FakeChatService::createAccount() {
    std::lock_guard lock(mutex_);
    failIfAsked();
    Account account = testAccount("created");
    accounts_.push_back(account);
    return account;
}

AccountSetupState FakeChatService::setupState(const Account&) {
    std::lock_guard lock(mutex_);
    if (setupStates_.size() > 1) {
        const AccountSetupState state = setupStates_.front();
        setupStates_.erase(setupStates_.begin());
        return state;
    }
    return setupStates_.front();
}

SignInProgress FakeChatService::nextSignIn(const SignInProgress& fallback) {
    if (signInResults_.empty()) return fallback;
    SignInProgress next = signInResults_.front();
    signInResults_.erase(signInResults_.begin());
    return next;
}

SignInProgress FakeChatService::beginSignIn(const std::string& secretKey) {
    std::lock_guard lock(mutex_);
    failIfAsked();
    if (!trimmed(secretKey).starts_with("nsec1"))
        throw Error(Error::Code::invalidSecretKey, "not an nsec");
    return nextSignIn(testSignIn());
}

std::optional<SignInProgress> FakeChatService::pendingSignIn(const std::string&) {
    std::lock_guard lock(mutex_);
    return pending_;
}

template <typename Value>
std::unique_ptr<Subscription> FakeChatService::feed(Feeds<Value>& feeds,
                                                    std::function<void(Value)> handler) {
    const int id = nextFeed_++;
    feeds.emplace(id, std::move(handler));
    return std::make_unique<FeedSubscription>([self = weak_from_this(), &feeds, id] {
        if (auto alive = self.lock()) {
            std::lock_guard lock(alive->mutex_);
            feeds.erase(id);
        }
    });
}

std::unique_ptr<Subscription> FakeChatService::signInUpdates(
    const std::string&, std::function<void(SignInProgress)> onUpdate, ErrorHandler) {
    std::lock_guard lock(mutex_);
    return feed(signInFeeds_, std::move(onUpdate));
}

SignInProgress FakeChatService::continueSignIn(const std::string&) {
    std::lock_guard lock(mutex_);
    failIfAsked();
    return nextSignIn(pending_ ? *pending_ : testSignIn());
}

SignInProgress FakeChatService::performSignIn(const SignInCommand& command,
                                              const SignInProgress& progress) {
    std::lock_guard lock(mutex_);
    failIfAsked();
    commands_.push_back(command);
    return nextSignIn(progress);
}

void FakeChatService::cancelSignIn(const std::string& accountId) {
    std::lock_guard lock(mutex_);
    cancelledSignIns_.push_back(accountId);
    pending_.reset();
    std::erase_if(accounts_, [&](const Account& account) { return account.id == accountId; });
}

// An npub1 followed by any name: the name is the account's id.
Member FakeChatService::resolveMember(const std::string& reference) {
    const std::string text = trimmed(reference);
    if (!text.starts_with("npub1")) throw Error(Error::Code::invalidMemberReference, "no npub");
    return {text.substr(5), text};
}

std::vector<MemberOutcome> FakeChatService::outcomes(const std::vector<Member>& members) {
    std::vector<MemberOutcome> result;
    for (std::size_t i = 0; i < members.size(); ++i)
        result.push_back({members[i].id, i < memberOutcomes_.size()
                                             ? memberOutcomes_[i]
                                             : MemberOutcome::Status::added});
    return result;
}

GroupCreation FakeChatService::createGroup(const std::string& name,
                                           const std::vector<Member>& members, const Account&) {
    std::lock_guard lock(mutex_);
    failIfAsked();
    createdGroups_.push_back({name, members});
    auto result = outcomes(members);
    const bool created =
        members.empty() || std::any_of(result.begin(), result.end(), [](const MemberOutcome& o) {
            return o.status == MemberOutcome::Status::added;
        });
    GroupCreation creation;
    if (created) creation.groupId = "group-" + std::to_string(createdGroups_.size());
    creation.outcomes = std::move(result);
    return creation;
}

std::vector<MemberOutcome> FakeChatService::invite(const std::vector<Member>& members,
                                                   const std::string&, const Account&) {
    std::lock_guard lock(mutex_);
    failIfAsked();
    invited_.push_back(members);
    return outcomes(members);
}

void FakeChatService::acceptInvitation(const std::string& groupId, const Account&) {
    std::lock_guard lock(mutex_);
    failIfAsked();
    accepted_.push_back(groupId);
}

void FakeChatService::declineInvitation(const std::string& groupId, const Account&) {
    std::lock_guard lock(mutex_);
    failIfAsked();
    declined_.push_back(groupId);
}

std::vector<GroupMember> FakeChatService::members(const std::string&, const Account&) {
    return {};
}

std::unique_ptr<Subscription> FakeChatService::chats(
    const Account&, std::function<void(std::vector<Chat>)> onUpdate, ErrorHandler) {
    std::lock_guard lock(mutex_);
    failIfAsked();
    if (notReadyCount_ > 0) {
        --notReadyCount_;
        throw Error(Error::Code::notReady, "not ready");
    }
    if (chats_) onUpdate(*chats_);
    return feed(chatFeeds_, std::move(onUpdate));
}

std::unique_ptr<Subscription> FakeChatService::conversation(
    const std::string& groupId, const Account&, std::function<void(Conversation)> onUpdate,
    ErrorHandler) {
    std::lock_guard lock(mutex_);
    failIfAsked();
    if (notReadyCount_ > 0) {
        --notReadyCount_;
        throw Error(Error::Code::notReady, "not ready");
    }
    if (auto found = conversations_.find(groupId); found != conversations_.end())
        onUpdate(found->second);
    return feed(conversationFeeds_, std::move(onUpdate));
}

void FakeChatService::sendText(const std::string& text, const std::string&, const Account&) {
    std::lock_guard lock(mutex_);
    failIfAsked();
    sentTexts_.push_back(text);
}

void FakeChatService::markRead(const std::string& messageId, const std::string&,
                               const Account&) {
    std::lock_guard lock(mutex_);
    readMarks_.push_back(messageId);
}

void FakeChatService::sendGroupEvent(std::uint64_t, const std::string&,
                                     const std::vector<std::vector<std::string>>&,
                                     const std::string&, const Account&) {}

std::unique_ptr<Subscription> FakeChatService::groupEvents(std::function<void(const GroupEvent&)>) {
    return std::make_unique<FeedSubscription>([] {});
}

Account testAccount(const std::string& name) {
    return {name, name, "npub1" + name, name};
}

Chat testChat(const std::string& id, bool invitation) {
    Chat chat;
    chat.id = id;
    chat.title = {ChatTitle::Kind::named, id, std::nullopt};
    chat.isInvitation = invitation;
    return chat;
}

ChatMessage testMessage(const std::string& id, MessageContent content) {
    ChatMessage message;
    message.id = id;
    message.senderId = "peer";
    message.senderName = "Peer";
    message.content = std::move(content);
    return message;
}

Conversation testConversation(std::vector<ChatMessage> messages, bool canSend) {
    Conversation conversation;
    conversation.title = {ChatTitle::Kind::named, "Group", std::nullopt};
    conversation.memberCount = 2;
    conversation.messages = std::move(messages);
    conversation.canSend = canSend;
    conversation.canInvite = true;
    return conversation;
}

SignInProgress testSignIn(std::uint64_t revision, bool ready,
                          std::vector<SignInProgress::Step> steps) {
    SignInProgress progress;
    progress.accountId = "imported";
    progress.revision = revision;
    progress.isReady = ready;
    progress.steps = std::move(steps);
    return progress;
}

}  // namespace kannu::test
