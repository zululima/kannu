#include "kannu/kannu_client.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <string_view>
#include <thread>

#include <marmot.h>

#include "mapping.h"

namespace kannu {

namespace {

// How long a reader thread waits for the next update before it checks whether to stop.
constexpr std::uint32_t pollMilliseconds = 250;
// Marmot's limits: a chat list window opens with at most 100 rows, a conversation window with
// at most 200.
constexpr std::uint32_t chatListRows = 100;
constexpr std::uint32_t conversationRows = 200;

std::string lastError() {
    char* message = marmot_last_error_message();
    std::string text = message ? message : "";
    marmot_string_free(message);
    return text;
}

void check(MarmotStatus status) {
    if (status != MARMOT_STATUS_OK) throw mapping::error(status, lastError());
}

// A record Marmot C returned, freed with its own function. Every one of them takes NULL.
template <typename T, void (*Free)(T*)>
class Owned {
public:
    Owned() = default;
    ~Owned() { Free(value_); }
    Owned(const Owned&) = delete;
    Owned& operator=(const Owned&) = delete;

    T** out() { return &value_; }
    T* get() const { return value_; }
    T* operator->() const { return value_; }
    T& operator*() const { return *value_; }
    explicit operator bool() const { return value_ != nullptr; }

private:
    T* value_ = nullptr;
};

using OwnedString = Owned<char, marmot_string_free>;

// Borrowed C strings for the length of one call.
class CStrings {
public:
    explicit CStrings(const std::vector<std::string>& values) {
        for (const auto& value : values) pointers_.push_back(value.c_str());
    }
    const char* const* data() const { return pointers_.empty() ? nullptr : pointers_.data(); }
    std::uintptr_t size() const { return pointers_.size(); }

private:
    std::vector<const char*> pointers_;
};

std::string randomToken() {
    std::random_device device;
    std::uniform_int_distribution<int> byte(0, 255);
    static constexpr char digits[] = "0123456789abcdef";
    std::string token;
    for (int i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) token += '-';
        const int value = byte(device);
        token += digits[value >> 4];
        token += digits[value & 15];
    }
    return token;
}

std::string trimmed(const std::string& text) {
    auto isSpace = [](unsigned char c) { return std::isspace(c) != 0; };
    auto begin = std::find_if_not(text.begin(), text.end(), isSpace);
    auto end = std::find_if_not(text.rbegin(), text.rend(), isSpace).base();
    return begin < end ? std::string(begin, end) : std::string();
}

// The SecretStore behind Marmot C's callback table. Marmot calls these on its worker threads,
// and an exception must not cross back into it.
struct StoreBox {
    std::shared_ptr<SecretStore> store;
};

template <typename Body>
std::uint32_t guarded(Body&& body) noexcept {
    try {
        return body();
    } catch (...) {
        return MARMOT_SECRET_STORE_STATUS_FAILED;
    }
}

SecretStore& storeOf(void* userData) {
    return *static_cast<StoreBox*>(userData)->store;
}

std::uint32_t hasSecretForLabel(void* userData, const char* label, std::uint8_t* present) {
    return guarded([&] {
        *present = storeOf(userData).hasSecretForLabel(label) ? 1 : 0;
        return MARMOT_SECRET_STORE_STATUS_OK;
    });
}

std::uint32_t hasSecretForAccountId(void* userData, const char* id, std::uint8_t* present) {
    return guarded([&] {
        *present = storeOf(userData).hasSecretForAccountId(id) ? 1 : 0;
        return MARMOT_SECRET_STORE_STATUS_OK;
    });
}

std::uint32_t writeSecret(void* userData, const char* label, const char* id, const char* secret) {
    return guarded([&] {
        storeOf(userData).writeSecret(label, id, secret);
        return MARMOT_SECRET_STORE_STATUS_OK;
    });
}

std::uint32_t loadSecret(void* userData, const char* label, const char* id, char** secret) {
    return guarded([&] {
        auto loaded = storeOf(userData).loadSecret(label, id);
        if (!loaded) return MARMOT_SECRET_STORE_STATUS_NOT_FOUND;
        char* copy = static_cast<char*>(std::malloc(loaded->size() + 1));
        if (copy) std::memcpy(copy, loaded->c_str(), loaded->size() + 1);
        std::fill(loaded->begin(), loaded->end(), '\0');
        if (!copy) return MARMOT_SECRET_STORE_STATUS_FAILED;
        *secret = copy;
        return MARMOT_SECRET_STORE_STATUS_OK;
    });
}

std::uint32_t removeSecret(void* userData, const char* label, const char* id) {
    return guarded([&] {
        storeOf(userData).removeSecret(label, id);
        return MARMOT_SECRET_STORE_STATUS_OK;
    });
}

void freeSecret(void*, char* secret) {
    if (!secret) return;
    explicit_bzero(secret, std::strlen(secret));
    std::free(secret);
}

void destroyStore(void* userData) {
    delete static_cast<StoreBox*>(userData);
}

}  // namespace

// Owns the Marmot C client. Every subscription keeps it alive, so no subscription outlives the
// client it reads from, as Marmot C requires.
struct KannuClient::Runtime {
    MarmotClient* client = nullptr;

    std::mutex eventsMutex;
    MarmotEventsSubscription* events = nullptr;
    std::thread eventThread;
    std::atomic<bool> stopping{false};

    std::mutex listenersMutex;
    std::uint64_t nextListener = 0;
    std::map<std::uint64_t, std::shared_ptr<std::function<void(const GroupEvent&)>>> listeners;

    std::mutex logMutex;
    std::function<void(const std::string&)> log;

    ~Runtime() {
        stopEvents();
        marmot_client_free(client);
    }

    void note(const std::string& line) {
        std::lock_guard lock(logMutex);
        if (log) log(line);
    }

    void readEvents() {
        while (!stopping) {
            Owned<MarmotEvent, marmot_event_free> event;
            const MarmotStatus status =
                marmot_events_subscription_next(events, pollMilliseconds, event.out());
            if (status == MARMOT_STATUS_TIMEOUT) continue;
            if (status != MARMOT_STATUS_OK) return;
            if (!event) continue;
            if (auto line = mapping::logLine(*event)) note(*line);
            if (auto groupEvent = mapping::groupEvent(*event)) deliver(*groupEvent);
        }
    }

    void deliver(const GroupEvent& event) {
        std::vector<std::shared_ptr<std::function<void(const GroupEvent&)>>> handlers;
        {
            std::lock_guard lock(listenersMutex);
            for (const auto& [id, handler] : listeners) handlers.push_back(handler);
        }
        for (const auto& handler : handlers) (*handler)(event);
    }

    void stopEvents() {
        std::lock_guard lock(eventsMutex);
        stopping = true;
        if (eventThread.joinable()) eventThread.join();
        marmot_events_subscription_free(events);
        events = nullptr;
    }
};

namespace {

// A thread that reads one Marmot C subscription until it is destroyed or the subscription ends.
class ReaderSubscription final : public Subscription {
public:
    ReaderSubscription(std::shared_ptr<KannuClient::Runtime> runtime,
                       std::function<void(const std::atomic<bool>& stop)> read,
                       std::function<void()> wake, std::function<void()> release)
        : runtime_(std::move(runtime)), wake_(std::move(wake)), release_(std::move(release)) {
        thread_ = std::thread([this, read = std::move(read)] { read(stop_); });
    }

    ~ReaderSubscription() override {
        stop_ = true;
        if (wake_) wake_();
        thread_.join();
        release_();
    }

private:
    std::shared_ptr<KannuClient::Runtime> runtime_;
    std::function<void()> wake_;
    std::function<void()> release_;
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

class ListenerSubscription final : public Subscription {
public:
    ListenerSubscription(std::shared_ptr<KannuClient::Runtime> runtime, std::uint64_t id)
        : runtime_(std::move(runtime)), id_(id) {}

    ~ListenerSubscription() override {
        std::lock_guard lock(runtime_->listenersMutex);
        runtime_->listeners.erase(id_);
    }

private:
    std::shared_ptr<KannuClient::Runtime> runtime_;
    std::uint64_t id_;
};

// Calls next until the reader is stopped, the subscription closes or it fails.
template <typename Snapshot, void (*Free)(Snapshot*), typename Handle>
void readUpdates(Handle* handle,
                 MarmotStatus (*next)(const Handle*, std::uint32_t, Snapshot**),
                 const std::atomic<bool>& stop,
                 const std::function<void(const Snapshot&)>& onUpdate,
                 const ErrorHandler& onError) {
    while (!stop) {
        Owned<Snapshot, Free> snapshot;
        const MarmotStatus status = next(handle, pollMilliseconds, snapshot.out());
        if (status == MARMOT_STATUS_TIMEOUT) continue;
        if (status == MARMOT_STATUS_OK) {
            if (snapshot) onUpdate(*snapshot);
            continue;
        }
        if (status != MARMOT_STATUS_CLOSED && !stop && onError)
            onError(mapping::error(status, lastError()));
        return;
    }
}

}  // namespace

KannuClient::KannuClient(Configuration configuration, std::shared_ptr<SecretStore> secretStore)
    : configuration_(std::move(configuration)), runtime_(std::make_shared<Runtime>()) {
    Owned<MarmotDeployment, marmot_deployment_free> deployment;
    check(marmot_deployment_neutral(deployment.out()));
    check(marmot_deployment_set_keychain_service(deployment.get(),
                                                 configuration_.keychainService.c_str()));

    MarmotSecretStore store{};
    StoreBox* box = nullptr;
    if (secretStore) {
        box = new StoreBox{std::move(secretStore)};
        store.user_data = box;
        store.has_secret_for_label = hasSecretForLabel;
        store.has_secret_for_account_id = hasSecretForAccountId;
        store.write_secret = writeSecret;
        store.load_secret = loadSecret;
        store.remove_secret = removeSecret;
        store.free_secret = freeSecret;
        store.destroy = destroyStore;
    }

    // Kannu draws no avatars or attachments yet, so Marmot fetches none: each fetch would show
    // the device's address to a server a group member chose.
    MarmotClientOptions options{};
    options.store = box ? &store : nullptr;
    options.attachment_acquisition_mode = MARMOT_ATTACHMENT_ACQUISITION_MODE_HOST_MANAGED;
    options.disable_public_avatar_acquisition = 1;

    const CStrings relays(configuration_.relays);
    const MarmotStatus status = marmot_client_new_with_configuration(
        configuration_.rootPath.c_str(), relays.data(), relays.size(), &options, deployment.get(),
        &runtime_->client);
    if (status != MARMOT_STATUS_OK) {
        // A constructor that fails never calls destroy: the box is still ours.
        delete box;
        throw mapping::error(status, lastError());
    }
}

KannuClient::~KannuClient() {
    try {
        close();
    } catch (...) {
    }
}

void KannuClient::setLog(std::function<void(const std::string&)> log) {
    std::lock_guard lock(runtime_->logMutex);
    runtime_->log = std::move(log);
}

void KannuClient::start() {
    check(marmot_client_start(runtime_->client));
    std::lock_guard lock(runtime_->eventsMutex);
    if (runtime_->eventThread.joinable()) return;
    check(marmot_subscribe_events(runtime_->client, &runtime_->events));
    runtime_->stopping = false;
    runtime_->eventThread = std::thread([runtime = runtime_.get()] { runtime->readEvents(); });
}

void KannuClient::close() {
    runtime_->stopEvents();
    bool closed = false;
    if (marmot_storage_is_closed(runtime_->client, &closed) == MARMOT_STATUS_OK && closed) return;
    check(marmot_client_shutdown_and_close(runtime_->client));
}

void KannuClient::connectivityRestored() {
    marmot_notify_connectivity_restored(runtime_->client);
}

// Accounts

Account KannuClient::account(const std::string& label, const std::string& id) const {
    MarmotClient* client = runtime_->client;
    Account result{id, label, id, {}};
    OwnedString npub;
    if (marmot_npub(client, id.c_str(), npub.out()) == MARMOT_STATUS_OK && npub)
        result.npub = npub.get();
    OwnedString name;
    if (marmot_display_name(client, id.c_str(), name.out()) == MARMOT_STATUS_OK && name) {
        result.displayName = name.get();
    } else {
        OwnedString pseudonym;
        if (marmot_default_profile_pseudonym(client, id.c_str(), pseudonym.out()) ==
                MARMOT_STATUS_OK &&
            pseudonym)
            result.displayName = pseudonym.get();
    }
    return result;
}

std::vector<Account> KannuClient::accounts() {
    Owned<MarmotAccountSummaryList, marmot_account_summary_list_free> list;
    check(marmot_list_accounts(runtime_->client, list.out()));
    std::vector<Account> result;
    for (std::size_t i = 0; list && i < list->len; ++i) {
        const MarmotAccountSummary& summary = list->items[i];
        if (summary.signed_out || summary.unlinked) continue;
        result.push_back(
            account(mapping::text(summary.label), mapping::text(summary.account_id_hex)));
    }
    return result;
}

Account KannuClient::createAccount() {
    std::set<std::string> existing;
    {
        Owned<MarmotAccountSummaryList, marmot_account_summary_list_free> list;
        check(marmot_list_accounts(runtime_->client, list.out()));
        for (std::size_t i = 0; list && i < list->len; ++i)
            existing.insert(mapping::text(list->items[i].account_id_hex));
    }
    const CStrings relays(configuration_.relays);
    const CStrings inbox(configuration_.inboxRelays);
    Owned<MarmotIdentityCreationResult, marmot_identity_creation_result_free> created;
    check(marmot_create_identity_with_profile(runtime_->client, relays.data(), relays.size(),
                                              relays.data(), relays.size(), inbox.data(),
                                              inbox.size(), created.out()));
    const std::string id = mapping::text(created->account.account_id_hex);
    // Marmot joins a second call to one still publishing and answers with that account.
    if (existing.contains(id))
        throw Error(Error::Code::accountAlreadyOnDevice, "an account is already being created");
    return account(mapping::text(created->account.label), id);
}

AccountSetupState KannuClient::setupState(const Account& account) {
    MarmotAccountSetupReadiness readiness{};
    check(marmot_account_setup_readiness(runtime_->client, account.reference.c_str(), &readiness));
    return mapping::setupState(readiness);
}

// Signing in with an existing key

namespace {

using OwnedSnapshot = Owned<MarmotOnboardingSnapshot, marmot_onboarding_snapshot_free>;

// NIP-19's bech32 form of a 32-byte secret key, checksum included. Marmot C answers a malformed
// nsec with its generic runtime status, so Kannu checks the form itself.
bool isSecretKey(const std::string& key) {
    static constexpr std::string_view charset = "qpzry9x8gf2tvdw0s3jn54khce6mua7l";
    static constexpr std::string_view prefix = "nsec1";
    // 32 bytes are 52 groups of five bits, and the checksum six more.
    if (!key.starts_with(prefix) || key.size() != prefix.size() + 52 + 6) return false;
    std::vector<std::uint8_t> values;
    for (char c : std::string_view("nsec")) values.push_back(static_cast<std::uint8_t>(c) >> 5);
    values.push_back(0);
    for (char c : std::string_view("nsec")) values.push_back(static_cast<std::uint8_t>(c) & 31);
    for (char c : std::string_view(key).substr(prefix.size())) {
        const auto at = charset.find(c);
        if (at == std::string_view::npos) return false;
        values.push_back(static_cast<std::uint8_t>(at));
    }
    static constexpr std::uint32_t generator[] = {0x3b6a57b2, 0x26508e6d, 0x1ea119fa,
                                                  0x3d4233dd, 0x2a1462b3};
    std::uint32_t check = 1;
    for (auto value : values) {
        const std::uint32_t top = check >> 25;
        check = ((check & 0x1ffffff) << 5) ^ value;
        for (int i = 0; i < 5; ++i)
            if ((top >> i) & 1) check ^= generator[i];
    }
    // The last data group carries four padding bits, which must be zero.
    const std::uint8_t lastDataGroup = values[values.size() - 7];
    return check == 1 && (lastDataGroup & 0x0f) == 0;
}

SignInProgress signedIn(const OwnedSnapshot& snapshot) {
    if (!snapshot) throw Error(Error::Code::other, "Marmot C returned no sign-in snapshot");
    return mapping::signIn(*snapshot);
}

}  // namespace

SignInProgress KannuClient::beginSignIn(const std::string& secretKey) {
    std::string key = trimmed(secretKey);
    // Marmot would take an npub too and open a read-only account.
    if (!isSecretKey(key)) {
        explicit_bzero(key.data(), key.size());
        throw Error(Error::Code::invalidSecretKey, "not an nsec");
    }
    const CStrings relays(configuration_.relays);
    const CStrings discovery(configuration_.discoveryRelays);
    const CStrings inbox(configuration_.inboxRelays);
    OwnedSnapshot snapshot;
    const MarmotStatus status = marmot_begin_onboarding_with_options(
        runtime_->client, key.c_str(), relays.data(), relays.size(), discovery.data(),
        discovery.size(), inbox.data(), inbox.size(), 0, snapshot.out());
    explicit_bzero(key.data(), key.size());
    if (status == MARMOT_STATUS_INVALID_IDENTITY)
        throw Error(Error::Code::invalidSecretKey, lastError());
    check(status);
    return signedIn(snapshot);
}

std::optional<SignInProgress> KannuClient::pendingSignIn(const std::string& accountId) {
    OwnedSnapshot snapshot;
    check(marmot_onboarding_snapshot(runtime_->client, accountId.c_str(), snapshot.out()));
    if (!snapshot || snapshot->ready) return std::nullopt;
    return mapping::signIn(*snapshot);
}

std::unique_ptr<Subscription> KannuClient::signInUpdates(
    const std::string& accountId, std::function<void(SignInProgress)> onUpdate,
    ErrorHandler onError) {
    MarmotOnboardingSubscription* subscription = nullptr;
    check(marmot_subscribe_onboarding(runtime_->client, accountId.c_str(), &subscription));
    auto deliver = [onUpdate = std::move(onUpdate)](const MarmotOnboardingSnapshot& snapshot) {
        onUpdate(mapping::signIn(snapshot));
    };
    return std::make_unique<ReaderSubscription>(
        runtime_,
        [subscription, deliver, onError = std::move(onError)](const std::atomic<bool>& stop) {
            OwnedSnapshot first;
            if (marmot_onboarding_subscription_snapshot(subscription, first.out()) ==
                    MARMOT_STATUS_OK &&
                first)
                deliver(*first);
            readUpdates<MarmotOnboardingSnapshot, marmot_onboarding_snapshot_free>(
                subscription, marmot_onboarding_subscription_next, stop, deliver, onError);
        },
        nullptr, [subscription] { marmot_onboarding_subscription_free(subscription); });
}

SignInProgress KannuClient::continueSignIn(const std::string& accountId) {
    OwnedSnapshot snapshot;
    check(marmot_run_onboarding(runtime_->client, accountId.c_str(), snapshot.out()));
    return signedIn(snapshot);
}

SignInProgress KannuClient::performSignIn(const SignInCommand& command,
                                          const SignInProgress& progress) {
    MarmotClient* client = runtime_->client;
    const char* account = progress.accountId.c_str();
    const auto step = static_cast<std::uint32_t>(mapping::marmotStep(command.step));
    const char* epoch = progress.recoveryEpoch ? progress.recoveryEpoch->c_str() : nullptr;
    OwnedSnapshot snapshot;
    using Kind = SignInCommand::Kind;
    switch (command.kind) {
    case Kind::retry:
        check(marmot_retry_onboarding_step(client, account, step, snapshot.out()));
        break;
    case Kind::continueWithout:
        check(marmot_continue_onboarding_without(client, account, step, snapshot.out()));
        break;
    case Kind::useRecommendedRelays:
        check(marmot_propose_onboarding_recommended_relays(client, account, step,
                                                           snapshot.out()));
        break;
    case Kind::discardProposal:
        check(marmot_cancel_onboarding_repair(client, account, snapshot.out()));
        break;
    // An attempt Marmot recovered accepts approvals only with its epoch.
    case Kind::approveProposal:
        check(epoch ? marmot_approve_onboarding_repair_in_epoch(client, account,
                                                                progress.revision, epoch,
                                                                snapshot.out())
                    : marmot_approve_onboarding_repair(client, account, progress.revision,
                                                       snapshot.out()));
        break;
    case Kind::acknowledgeDeviceNotice:
        check(epoch ? marmot_acknowledge_onboarding_single_device_in_epoch(
                          client, account, progress.revision, epoch, snapshot.out())
                    : marmot_acknowledge_onboarding_single_device(client, account,
                                                                  progress.revision,
                                                                  snapshot.out()));
        break;
    }
    return signedIn(snapshot);
}

void KannuClient::cancelSignIn(const std::string& accountId) {
    check(marmot_cancel_onboarding(runtime_->client, accountId.c_str()));
    // Cancelling only signs the key out. Nothing of a key the user backed out of should stay
    // on the device.
    check(marmot_remove_account(runtime_->client, accountId.c_str()));
}

// Groups

Member KannuClient::resolveMember(const std::string& reference) {
    const std::string text = trimmed(reference);
    Owned<MarmotMemberRef, marmot_member_ref_free> member;
    if (text.empty() ||
        marmot_normalize_member_ref(runtime_->client, text.c_str(), member.out()) !=
            MARMOT_STATUS_OK ||
        !member)
        throw Error(Error::Code::invalidMemberReference, "not a member reference");
    return {mapping::text(member->account_id_hex), mapping::text(member->npub)};
}

GroupCreation KannuClient::createGroup(const std::string& name, const std::vector<Member>& members,
                                       const Account& account) {
    std::vector<std::string> ids;
    for (const auto& member : members) ids.push_back(member.id);
    const CStrings refs(ids);
    Owned<MarmotGroupCreationResult, marmot_group_creation_free> created;
    check(marmot_create_group(runtime_->client, account.reference.c_str(), name.c_str(),
                              refs.data(), refs.size(), nullptr, created.out()));
    GroupCreation result;
    result.groupId = mapping::optionalText(created->group_id_hex);
    for (std::size_t i = 0; i < created->member_outcomes_len; ++i)
        result.outcomes.push_back(mapping::outcome(created->member_outcomes[i]));
    return result;
}

std::vector<MemberOutcome> KannuClient::invite(const std::vector<Member>& members,
                                               const std::string& groupId,
                                               const Account& account) {
    std::vector<std::string> ids;
    for (const auto& member : members) ids.push_back(member.id);
    const CStrings refs(ids);
    Owned<MarmotInviteMembersResult, marmot_invite_members_free> invited;
    check(marmot_invite_members(runtime_->client, account.reference.c_str(), groupId.c_str(),
                                refs.data(), refs.size(), invited.out()));
    std::vector<MemberOutcome> result;
    for (std::size_t i = 0; i < invited->member_outcomes_len; ++i)
        result.push_back(mapping::outcome(invited->member_outcomes[i]));
    return result;
}

void KannuClient::acceptInvitation(const std::string& groupId, const Account& account) {
    Owned<MarmotAppGroupRecord, marmot_app_group_record_free> group;
    check(marmot_accept_group_invite(runtime_->client, account.reference.c_str(), groupId.c_str(),
                                     group.out()));
}

void KannuClient::declineInvitation(const std::string& groupId, const Account& account) {
    Owned<MarmotGroupInviteDeclineResult, marmot_group_invite_decline_result_free> declined;
    check(marmot_decline_group_invite(runtime_->client, account.reference.c_str(), groupId.c_str(),
                                      declined.out()));
}

std::vector<GroupMember> KannuClient::members(const std::string& groupId, const Account& account) {
    Owned<MarmotAppGroupMemberRecordList, marmot_app_group_member_record_list_free> records;
    check(marmot_group_members(runtime_->client, account.reference.c_str(), groupId.c_str(),
                               records.out()));
    std::vector<GroupMember> result;
    for (std::size_t i = 0; records && i < records->len; ++i) {
        const std::string id = mapping::text(records->items[i].member_id_hex);
        result.push_back({id, this->account({}, id).displayName});
    }
    return result;
}

// Chat list and chat

std::unique_ptr<Subscription> KannuClient::chats(const Account& account,
                                                 std::function<void(std::vector<Chat>)> onUpdate,
                                                 ErrorHandler onError) {
    MarmotChatListWindowSubscription* window = nullptr;
    const std::uint32_t rows = chatListRows;
    check(marmot_open_chat_list_window(runtime_->client, account.reference.c_str(),
                                       MARMOT_CHAT_LIST_VIEW_CHATS, &rows, &window));
    auto deliver = [onUpdate = std::move(onUpdate), ownId = account.id](
                       const MarmotChatListWindowSnapshot& snapshot) {
        onUpdate(mapping::chats(snapshot, ownId));
    };
    return std::make_unique<ReaderSubscription>(
        runtime_,
        [window, deliver, onError = std::move(onError)](const std::atomic<bool>& stop) {
            Owned<MarmotChatListWindowSnapshot, marmot_chat_list_window_snapshot_free> first;
            if (marmot_chat_list_window_subscription_snapshot(window, first.out()) ==
                    MARMOT_STATUS_OK &&
                first)
                deliver(*first);
            readUpdates<MarmotChatListWindowSnapshot, marmot_chat_list_window_snapshot_free>(
                window, marmot_chat_list_window_subscription_next, stop, deliver, onError);
        },
        nullptr, [window] { marmot_chat_list_window_subscription_free(window); });
}

std::unique_ptr<Subscription> KannuClient::conversation(const std::string& groupId,
                                                        const Account& account,
                                                        std::function<void(Conversation)> onUpdate,
                                                        ErrorHandler onError) {
    MarmotConversationWindowSubscription* window = nullptr;
    const std::uint32_t rows = conversationRows;
    check(marmot_open_conversation_window(runtime_->client, account.reference.c_str(),
                                          groupId.c_str(), MARMOT_CONVERSATION_OPEN_MODE_LATEST,
                                          nullptr, &rows, 0, &window));
    auto deliver = [onUpdate = std::move(onUpdate)](
                       const MarmotConversationWindowSnapshot& snapshot) {
        onUpdate(mapping::conversation(snapshot));
    };
    return std::make_unique<ReaderSubscription>(
        runtime_,
        [window, deliver, onError = std::move(onError)](const std::atomic<bool>& stop) {
            Owned<MarmotConversationWindowSnapshot, marmot_conversation_window_snapshot_free> first;
            if (marmot_conversation_window_subscription_snapshot(window, first.out()) ==
                    MARMOT_STATUS_OK &&
                first)
                deliver(*first);
            readUpdates<MarmotConversationWindowSnapshot, marmot_conversation_window_snapshot_free>(
                window, marmot_conversation_window_subscription_next, stop, deliver, onError);
        },
        [window] { marmot_conversation_window_subscription_cancel(window); },
        [window] { marmot_conversation_window_subscription_free(window); });
}

void KannuClient::sendText(const std::string& text, const std::string& groupId,
                           const Account& account) {
    // Marmot records the message before any relay answers and shows it in the open conversation
    // as pending, so the chat view needs no copy of its own.
    const std::string token = randomToken();
    Owned<MarmotLocalSendAcceptance, marmot_local_send_acceptance_free> accepted;
    check(marmot_send_text_with_client_token(runtime_->client, account.reference.c_str(),
                                             groupId.c_str(), text.c_str(), token.c_str(),
                                             accepted.out()));
}

void KannuClient::markRead(const std::string& messageId, const std::string& groupId,
                           const Account& account) {
    Owned<MarmotChatListRow, marmot_chat_list_row_free> row;
    check(marmot_mark_timeline_message_read(runtime_->client, account.reference.c_str(),
                                            groupId.c_str(), messageId.c_str(), row.out()));
}

// Group events

void KannuClient::sendGroupEvent(std::uint64_t kind, const std::string& content,
                                 const std::vector<std::vector<std::string>>& tags,
                                 const std::string& groupId, const Account& account) {
    std::vector<CStrings> values;
    values.reserve(tags.size());
    std::vector<MarmotStringArray> rows;
    for (const auto& tag : tags) {
        values.emplace_back(tag);
        rows.push_back({values.back().data(), values.back().size()});
    }
    Owned<MarmotSendSummary, marmot_send_summary_free> summary;
    check(marmot_send_custom_event(runtime_->client, account.reference.c_str(), groupId.c_str(),
                                   kind, rows.empty() ? nullptr : rows.data(), rows.size(),
                                   content.c_str(), summary.out()));
    static constexpr const char* dispositions[] = {"published", "acceptedPending",
                                                   "completionUnknown"};
    const auto disposition = static_cast<std::size_t>(summary->accept_disposition);
    runtime_->note("Marmot took " + std::to_string(kind) + ": " +
                   (disposition < 3 ? dispositions[disposition] : "unknown") + ", published " +
                   std::to_string(summary->published));
}

std::unique_ptr<Subscription> KannuClient::groupEvents(
    std::function<void(const GroupEvent&)> onEvent) {
    std::lock_guard lock(runtime_->listenersMutex);
    const std::uint64_t id = runtime_->nextListener++;
    runtime_->listeners.emplace(
        id, std::make_shared<std::function<void(const GroupEvent&)>>(std::move(onEvent)));
    return std::make_unique<ListenerSubscription>(runtime_, id);
}

}  // namespace kannu
