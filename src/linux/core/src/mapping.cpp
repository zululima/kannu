#include "mapping.h"

#include <algorithm>

namespace kannu::mapping {

std::string text(const char* value) {
    return value ? std::string(value) : std::string();
}

std::optional<std::string> optionalText(const char* value) {
    if (!value) return std::nullopt;
    return std::string(value);
}

ChatTitle title(const MarmotPresentationText& text) {
    switch (text.tag) {
    case MARMOT_PRESENTATION_TEXT_LITERAL:
        return {ChatTitle::Kind::named, mapping::text(text.LITERAL.text), std::nullopt};
    case MARMOT_PRESENTATION_TEXT_UNNAMED_GROUP: {
        std::optional<int> count;
        if (text.UNNAMED_GROUP.has_member_count)
            count = static_cast<int>(text.UNNAMED_GROUP.member_count);
        return {ChatTitle::Kind::unnamedGroup, {}, count};
    }
    case MARMOT_PRESENTATION_TEXT_UNAVAILABLE_CONVERSATION:
        break;
    }
    return {ChatTitle::Kind::unavailable, {}, std::nullopt};
}

AccountSetupState setupState(MarmotAccountSetupReadiness readiness) {
    switch (readiness) {
    case MARMOT_ACCOUNT_SETUP_READINESS_INITIALIZING:
        return AccountSetupState::initializing;
    case MARMOT_ACCOUNT_SETUP_READINESS_LOCAL_READY:
        return AccountSetupState::localReady;
    case MARMOT_ACCOUNT_SETUP_READINESS_PUBLISHING:
        return AccountSetupState::publishing;
    case MARMOT_ACCOUNT_SETUP_READINESS_NETWORK_READY:
        return AccountSetupState::networkReady;
    case MARMOT_ACCOUNT_SETUP_READINESS_RECOVERY_REQUIRED:
        return AccountSetupState::recoveryRequired;
    }
    return AccountSetupState::initializing;
}

MemberOutcome outcome(const MarmotMemberResolutionOutcome& outcome) {
    using Status = MemberOutcome::Status;
    Status status = Status::lookupIncomplete;
    switch (outcome.status) {
    case MARMOT_MEMBER_RESOLUTION_STATUS_SELECTED:
        status = Status::added;
        break;
    case MARMOT_MEMBER_RESOLUTION_STATUS_MISSING_KEY_PACKAGE:
    case MARMOT_MEMBER_RESOLUTION_STATUS_INVALID_KEY_PACKAGE:
        status = Status::notReachable;
        break;
    case MARMOT_MEMBER_RESOLUTION_STATUS_OBSOLETE_KEY_PACKAGE:
    case MARMOT_MEMBER_RESOLUTION_STATUS_INCOMPATIBLE_KEY_PACKAGE:
        status = Status::needsAppUpdate;
        break;
    case MARMOT_MEMBER_RESOLUTION_STATUS_MISSING_INBOX_ROUTE:
        status = Status::noInboxRelay;
        break;
    case MARMOT_MEMBER_RESOLUTION_STATUS_INCOMPLETE:
        status = Status::lookupIncomplete;
        break;
    }
    return {text(outcome.account_id_hex), status};
}

SignInProgress signIn(const MarmotOnboardingSnapshot& snapshot) {
    SignInProgress progress;
    progress.accountId = text(snapshot.account_id_hex);
    progress.revision = snapshot.revision;
    progress.recoveryEpoch = optionalText(snapshot.recovery_epoch);
    progress.isReady = snapshot.ready && !snapshot.cancellation_pending;
    for (std::size_t i = 0; i < snapshot.steps_len; ++i)
        progress.steps.push_back(step(snapshot.steps[i]));
    if (const MarmotOnboardingRepairProposal* proposal = snapshot.proposal) {
        SignInProgress::Proposal mapped{stepKind(proposal->step), {}, proposal->inconclusive};
        auto add = [&](char** relays, std::size_t count) {
            for (std::size_t i = 0; i < count; ++i) {
                const std::string relay = text(relays[i]);
                if (std::find(mapped.relays.begin(), mapped.relays.end(), relay) ==
                    mapped.relays.end())
                    mapped.relays.push_back(relay);
            }
        };
        add(proposal->read_relays, proposal->read_relays_len);
        add(proposal->write_relays, proposal->write_relays_len);
        progress.proposal = std::move(mapped);
    }
    if (const MarmotOnboardingSingleDeviceNotice* notice = snapshot.single_device_notice) {
        switch (notice->discovery) {
        case MARMOT_ONBOARDING_DEVICE_DISCOVERY_NONE_FOUND:
            progress.otherDevices = SignInProgress::OtherDevices::noneFound;
            break;
        case MARMOT_ONBOARDING_DEVICE_DISCOVERY_OTHER_INSTALLATION_POSSIBLE:
            progress.otherDevices = SignInProgress::OtherDevices::possible;
            break;
        default:
            progress.otherDevices = SignInProgress::OtherDevices::unknown;
            break;
        }
    }
    return progress;
}

SignInProgress::Step step(const MarmotOnboardingStepState& state) {
    using Status = SignInProgress::Status;
    using Action = SignInProgress::Action;
    SignInProgress::Step result;
    result.kind = stepKind(state.step);
    switch (state.status) {
    case MARMOT_ONBOARDING_STATUS_PENDING:
        result.status = Status::pending;
        break;
    case MARMOT_ONBOARDING_STATUS_CHECKING:
    case MARMOT_ONBOARDING_STATUS_WAITING_FOR_SIGNER:
        result.status = Status::checking;
        break;
    case MARMOT_ONBOARDING_STATUS_PASSED:
        result.status = Status::passed;
        break;
    case MARMOT_ONBOARDING_STATUS_NEEDS_INPUT:
        result.status = Status::needsInput;
        break;
    case MARMOT_ONBOARDING_STATUS_RETRYABLE_FAILURE:
        result.status = Status::failed;
        break;
    case MARMOT_ONBOARDING_STATUS_SKIPPED:
        result.status = Status::skipped;
        break;
    }
    for (std::size_t i = 0; i < state.actions_len; ++i) {
        switch (state.actions[i]) {
        case MARMOT_ONBOARDING_ACTION_RETRY:
            result.actions.push_back(Action::retry);
            break;
        case MARMOT_ONBOARDING_ACTION_CONTINUE_WITHOUT:
            result.actions.push_back(Action::continueWithout);
            break;
        case MARMOT_ONBOARDING_ACTION_USE_RECOMMENDED_RELAYS:
            result.actions.push_back(Action::useRecommendedRelays);
            break;
        case MARMOT_ONBOARDING_ACTION_CONTINUE_ANYWAY:
            result.actions.push_back(Action::continueAnyway);
            break;
        default:
            break;
        }
    }
    for (std::size_t i = 0; i < state.findings_len; ++i) {
        const auto found = problem(state.findings[i].issue);
        if (found && std::find(result.problems.begin(), result.problems.end(), *found) ==
                         result.problems.end())
            result.problems.push_back(*found);
    }
    return result;
}

SignInProgress::StepKind stepKind(MarmotOnboardingStep step) {
    using Kind = SignInProgress::StepKind;
    switch (step) {
    case MARMOT_ONBOARDING_STEP_PROFILE:
        return Kind::profile;
    case MARMOT_ONBOARDING_STEP_FOLLOWS:
        return Kind::follows;
    case MARMOT_ONBOARDING_STEP_RELAYS:
        return Kind::relays;
    case MARMOT_ONBOARDING_STEP_INBOX_RELAYS:
        return Kind::inboxRelays;
    case MARMOT_ONBOARDING_STEP_SINGLE_DEVICE:
        return Kind::deviceNotice;
    case MARMOT_ONBOARDING_STEP_KEY_PACKAGE:
        return Kind::keyPackage;
    }
    return Kind::profile;
}

MarmotOnboardingStep marmotStep(SignInProgress::StepKind kind) {
    using Kind = SignInProgress::StepKind;
    switch (kind) {
    case Kind::profile:
        return MARMOT_ONBOARDING_STEP_PROFILE;
    case Kind::follows:
        return MARMOT_ONBOARDING_STEP_FOLLOWS;
    case Kind::relays:
        return MARMOT_ONBOARDING_STEP_RELAYS;
    case Kind::inboxRelays:
        return MARMOT_ONBOARDING_STEP_INBOX_RELAYS;
    case Kind::deviceNotice:
        return MARMOT_ONBOARDING_STEP_SINGLE_DEVICE;
    case Kind::keyPackage:
        return MARMOT_ONBOARDING_STEP_KEY_PACKAGE;
    }
    return MARMOT_ONBOARDING_STEP_PROFILE;
}

std::optional<SignInProgress::Problem> problem(MarmotOnboardingIssue issue) {
    using Problem = SignInProgress::Problem;
    switch (issue) {
    case MARMOT_ONBOARDING_ISSUE_INSPECTION_COMPLETED:
    case MARMOT_ONBOARDING_ISSUE_OTHER_INSTALLATION_POSSIBLE:
    case MARMOT_ONBOARDING_ISSUE_MULTI_DEVICE_UNSUPPORTED:
        return std::nullopt;
    case MARMOT_ONBOARDING_ISSUE_MISSING:
        return Problem::missing;
    case MARMOT_ONBOARDING_ISSUE_UNREACHABLE:
    case MARMOT_ONBOARDING_ISSUE_TIMED_OUT:
    case MARMOT_ONBOARDING_ISSUE_NO_USABLE_ROUTE:
    case MARMOT_ONBOARDING_ISSUE_DISCOVERY_INCOMPLETE:
    case MARMOT_ONBOARDING_ISSUE_INTERRUPTED:
        return Problem::unreachable;
    case MARMOT_ONBOARDING_ISSUE_AUTHENTICATION_REQUIRED:
    case MARMOT_ONBOARDING_ISSUE_PAYMENT_REQUIRED:
    case MARMOT_ONBOARDING_ISSUE_ACCESS_RESTRICTED:
    case MARMOT_ONBOARDING_ISSUE_RATE_LIMITED:
    case MARMOT_ONBOARDING_ISSUE_PUBLICATION_FAILED:
        return Problem::refused;
    case MARMOT_ONBOARDING_ISSUE_MALFORMED:
    case MARMOT_ONBOARDING_ISSUE_FUTURE_DATED:
    case MARMOT_ONBOARDING_ISSUE_INVALID_RELAY:
    case MARMOT_ONBOARDING_ISSUE_RETIRED_RELAY:
    case MARMOT_ONBOARDING_ISSUE_UNSAFE_RELAY:
    case MARMOT_ONBOARDING_ISSUE_TOO_MANY_RELAYS:
        return Problem::invalid;
    case MARMOT_ONBOARDING_ISSUE_SIGNER_UNAVAILABLE:
    case MARMOT_ONBOARDING_ISSUE_SIGNER_REJECTED:
    case MARMOT_ONBOARDING_ISSUE_RECORD_CHANGED:
        return Problem::other;
    }
    return Problem::other;
}

std::vector<Chat> chats(const MarmotChatListWindowSnapshot& snapshot, const std::string& ownId) {
    std::vector<Chat> result;
    result.reserve(snapshot.rows_len);
    for (std::size_t i = 0; i < snapshot.rows_len; ++i)
        result.push_back(chat(snapshot.rows[i], ownId));
    return result;
}

Chat chat(const MarmotPresentedChatRow& presented, const std::string& ownId) {
    const MarmotChatListRow& row = presented.row;
    Chat chat;
    chat.id = text(row.group_id_hex);
    chat.title = title(presented.presentation.title);
    chat.isInvitation = row.pending_confirmation;
    chat.unreadCount = static_cast<int>(row.unread_count);
    chat.lastActivity = row.activity_sort_at;
    const MarmotChatListMessagePreview* last = row.last_message;
    if (presented.preview.tag == MARMOT_SELECTED_CHAT_PREVIEW_MESSAGE && last) {
        if (auto shown = content(last->kind, last->plaintext, last->deleted, last->group_system)) {
            chat.preview = ChatPreview{optionalText(last->sender_display_name),
                                       text(last->sender) == ownId, *shown, last->timeline_at};
        }
    }
    return chat;
}

Conversation conversation(const MarmotConversationWindowSnapshot& snapshot) {
    std::map<std::string, std::string> names;
    for (std::size_t i = 0; i < snapshot.identities_len; ++i) {
        const auto& identity = snapshot.identities[i];
        names.emplace(text(identity.account_id_hex), text(identity.display_name));
    }
    Conversation result;
    result.title = title(snapshot.header.selected.title);
    if (snapshot.header.has_member_count)
        result.memberCount = static_cast<int>(snapshot.header.member_count);
    for (std::size_t i = 0; i < snapshot.messages_len; ++i) {
        if (auto shown = message(snapshot.messages[i].timeline, names))
            result.messages.push_back(std::move(*shown));
    }
    result.isInvitation = snapshot.pending_confirmation;
    result.canSend = snapshot.header.capabilities.can_send;
    result.canInvite = snapshot.header.capabilities.can_invite;
    return result;
}

std::optional<ChatMessage> message(const MarmotTimelineMessageRecord& record,
                                   const std::map<std::string, std::string>& names) {
    auto shown = content(record.kind, record.plaintext, record.deleted, record.group_system);
    if (!shown) return std::nullopt;
    ChatMessage result;
    result.id = text(record.message_id_hex);
    result.senderId = text(record.sender);
    if (auto name = names.find(result.senderId); name != names.end())
        result.senderName = name->second;
    result.isOwn = text(record.direction) == "sent";
    result.content = std::move(*shown);
    result.sentAt = record.timeline_at;
    if (result.isOwn) result.delivery = delivery(record);
    return result;
}

Delivery delivery(const MarmotTimelineMessageRecord& record) {
    if (record.source_message_id_hex || record.recipient_confirmed) return Delivery::sent;
    if (text(record.invalidation_status) == "local_publish_failed") return Delivery::failed;
    return Delivery::pending;
}

std::optional<MessageContent> content(std::uint64_t kind, const char* plaintext, bool deleted,
                                      const MarmotGroupSystemEvent* system) {
    if (system) return MessageContent{systemEvent(*system)};
    if (kind != GroupMessage::chatKind) return std::nullopt;
    if (deleted) return MessageContent{DeletedMessage{}};
    return MessageContent{text(plaintext)};
}

SystemEvent systemEvent(const MarmotGroupSystemEvent& event) {
    const std::string type = text(event.system_type);
    SystemEvent::Kind kind = SystemEvent::Kind::other;
    if (type == "member_added") kind = SystemEvent::Kind::memberAdded;
    else if (type == "member_removed") kind = SystemEvent::Kind::memberRemoved;
    else if (type == "member_left") kind = SystemEvent::Kind::memberLeft;
    else if (type == "group_renamed") kind = SystemEvent::Kind::groupRenamed;
    return {kind, optionalText(event.actor_display_name), optionalText(event.subject_display_name),
            optionalText(event.name)};
}

std::optional<GroupEvent> groupEvent(const MarmotEvent& event) {
    switch (event.tag) {
    case MARMOT_EVENT_MESSAGE_RECEIVED: {
        const MarmotRuntimeMessageReceived& received = event.MESSAGE_RECEIVED.received;
        const MarmotReceivedMessage& message = received.message;
        GroupMessage payload;
        payload.id = text(message.message_id_hex);
        payload.senderId = text(message.sender);
        payload.kind = message.kind;
        payload.content = text(message.plaintext);
        payload.sentAt = message.recorded_at;
        for (std::size_t i = 0; i < message.tags_len; ++i) {
            const MarmotMessageTag& tag = message.tags[i];
            std::vector<std::string> values;
            for (std::size_t j = 0; j < tag.values_len; ++j) values.push_back(text(tag.values[j]));
            payload.tags.push_back(std::move(values));
        }
        return GroupEvent{text(received.account_id_hex), text(message.group_id_hex),
                          std::move(payload)};
    }
    case MARMOT_EVENT_GROUP_JOINED:
        return GroupEvent{text(event.GROUP_JOINED.account_id_hex),
                          text(event.GROUP_JOINED.group_id_hex), GroupJoined{}};
    case MARMOT_EVENT_GROUP_STATE_UPDATED:
        return GroupEvent{text(event.GROUP_STATE_UPDATED.account_id_hex),
                          text(event.GROUP_STATE_UPDATED.group_id_hex), GroupStateChanged{}};
    default:
        return std::nullopt;
    }
}

std::optional<std::string> logLine(const MarmotEvent& event) {
    auto group = [](const char* id) { return "group " + text(id).substr(0, 8) + ": "; };
    switch (event.tag) {
    case MARMOT_EVENT_GROUP_JOINED:
        return group(event.GROUP_JOINED.group_id_hex) + "joined";
    case MARMOT_EVENT_GROUP_STATE_UPDATED:
        return group(event.GROUP_STATE_UPDATED.group_id_hex) + "state updated";
    case MARMOT_EVENT_ACCOUNT_ERROR:
        return "account error: " + text(event.ACCOUNT_ERROR.message);
    case MARMOT_EVENT_EPOCH_STALL_ESCALATED: {
        const auto& stall = event.EPOCH_STALL_ESCALATED;
        return group(stall.group_id_hex) + "stuck at epoch " + std::to_string(stall.stalled_epoch) +
               " after " + std::to_string(stall.arms) + " backfills";
    }
    case MARMOT_EVENT_GROUP_CHANGE_SUPERSEDED: {
        const auto& lost = event.GROUP_CHANGE_SUPERSEDED;
        return group(lost.group_id_hex) + "its " + text(lost.kind) + " lost a race, " +
               text(lost.outcome) + ", " + text(lost.reason);
    }
    default:
        return std::nullopt;
    }
}

Error error(MarmotStatus status, const std::string& detail) {
    const std::string described = "Marmot C status " + std::to_string(static_cast<int>(status)) +
                                  (detail.empty() ? std::string() : ": " + detail);
    switch (status) {
    case MARMOT_STATUS_RUNTIME_BUSY:
        return Error(Error::Code::storageBusy, described);
    case MARMOT_STATUS_INVALID_IDENTITY:
    case MARMOT_STATUS_INVALID_HEX:
        return Error(Error::Code::invalidMemberReference, described);
    case MARMOT_STATUS_DUPLICATE_IDENTITY:
        return Error(Error::Code::accountAlreadyOnDevice, described);
    case MARMOT_STATUS_CHAT_PRESENTATION_NOT_READY:
    case MARMOT_STATUS_CONVERSATION_WINDOW_NOT_READY:
        return Error(Error::Code::notReady, described);
    default:
        return Error(Error::Code::other, described);
    }
}

}  // namespace kannu::mapping
