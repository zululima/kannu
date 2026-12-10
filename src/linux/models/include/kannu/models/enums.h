#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

// The typed values the views turn into text. QML wants enum values in upper case, so these
// mirror kannu_core's enums value for value, with a None first where the core has an empty
// optional.
namespace KannuEnums {
Q_NAMESPACE
QML_NAMED_ELEMENT(Kannu)
Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")

enum class Phase { Loading, Unavailable, Welcome, SigningIn, Ready };
Q_ENUM_NS(Phase)

enum class ErrorCode {
    None,
    StorageBusy,
    InvalidMemberReference,
    InvalidSecretKey,
    AccountAlreadyOnDevice,
    NotReady,
    MicrophoneUnavailable,
    Other,
};
Q_ENUM_NS(ErrorCode)

enum class SetupState { None, Initializing, LocalReady, Publishing, NetworkReady, RecoveryRequired };
Q_ENUM_NS(SetupState)

enum class TitleKind { Named, UnnamedGroup, Unavailable };
Q_ENUM_NS(TitleKind)

enum class ContentKind { Text, System, Deleted };
Q_ENUM_NS(ContentKind)

enum class SystemEventKind { MemberAdded, MemberRemoved, MemberLeft, GroupRenamed, Other };
Q_ENUM_NS(SystemEventKind)

enum class Delivery { None, Pending, Sent, Failed };
Q_ENUM_NS(Delivery)

enum class OutcomeStatus { Added, NotReachable, NeedsAppUpdate, NoInboxRelay, LookupIncomplete };
Q_ENUM_NS(OutcomeStatus)

enum class MemberProblem { None, NotAKey, IsYourself, AlreadyListed };
Q_ENUM_NS(MemberProblem)

enum class SignInStep { Profile, Follows, Relays, InboxRelays, DeviceNotice, KeyPackage };
Q_ENUM_NS(SignInStep)

enum class SignInStatus { Pending, Checking, Passed, NeedsInput, Failed, Skipped };
Q_ENUM_NS(SignInStatus)

enum class SignInAction { Retry, ContinueWithout, UseRecommendedRelays, ContinueAnyway };
Q_ENUM_NS(SignInAction)

enum class SignInProblem { Missing, Unreachable, Refused, Invalid, Other };
Q_ENUM_NS(SignInProblem)

enum class OtherDevices { None, NoneFound, Possible, Unknown };
Q_ENUM_NS(OtherDevices)

enum class LinkState { None, Connecting, Connected, Failed };
Q_ENUM_NS(LinkState)

enum class SignInCommand {
    Retry,
    ContinueWithout,
    UseRecommendedRelays,
    ApproveProposal,
    DiscardProposal,
    AcknowledgeDeviceNotice,
};
Q_ENUM_NS(SignInCommand)

}  // namespace KannuEnums
