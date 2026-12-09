#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include <marmot.h>

#include "kannu/models.h"

// Marmot C's records turned into Kannu's models. Nothing here calls into Marmot C's runtime.
namespace kannu::mapping {

std::string text(const char* value);
std::optional<std::string> optionalText(const char* value);

ChatTitle title(const MarmotPresentationText& text);
AccountSetupState setupState(MarmotAccountSetupReadiness readiness);
MemberOutcome outcome(const MarmotMemberResolutionOutcome& outcome);

SignInProgress signIn(const MarmotOnboardingSnapshot& snapshot);
SignInProgress::Step step(const MarmotOnboardingStepState& state);
SignInProgress::StepKind stepKind(MarmotOnboardingStep step);
MarmotOnboardingStep marmotStep(SignInProgress::StepKind kind);
// Empty for a finding that reports no problem.
std::optional<SignInProgress::Problem> problem(MarmotOnboardingIssue issue);

std::vector<Chat> chats(const MarmotChatListWindowSnapshot& snapshot, const std::string& ownId);
Chat chat(const MarmotPresentedChatRow& presented, const std::string& ownId);
Conversation conversation(const MarmotConversationWindowSnapshot& snapshot);
// Empty for a row the chat view does not draw: an app-defined event such as a voice room's join.
std::optional<ChatMessage> message(const MarmotTimelineMessageRecord& record,
                                   const std::map<std::string, std::string>& names);
Delivery delivery(const MarmotTimelineMessageRecord& record);
std::optional<MessageContent> content(std::uint64_t kind, const char* plaintext, bool deleted,
                                      const MarmotGroupSystemEvent* system);
SystemEvent systemEvent(const MarmotGroupSystemEvent& event);

std::optional<GroupEvent> groupEvent(const MarmotEvent& event);
// What the debug log keeps of an event: the group's state and Marmot's own faults, never a
// message.
std::optional<std::string> logLine(const MarmotEvent& event);

Error error(MarmotStatus status, const std::string& detail);

}  // namespace kannu::mapping
