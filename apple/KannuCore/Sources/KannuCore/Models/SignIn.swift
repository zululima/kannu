import Foundation

/// MarmotKit's checks on an existing key before it may chat, as one complete state. Every
/// update replaces the previous one.
public struct SignInProgress: Sendable, Equatable {
    public enum StepKind: Sendable, Equatable {
        case profile
        case follows
        case relays
        case inboxRelays
        case deviceNotice
        case keyPackage
    }

    public enum Status: Sendable, Equatable {
        case pending
        case checking
        case passed
        case needsInput
        case failed
        case skipped
    }

    /// What the user may do about a step. MarmotKit offers more (editing relays, profile and
    /// follows by hand); those are not built yet and are left out here.
    public enum Action: Sendable, Equatable {
        case retry
        case continueWithout
        case useRecommendedRelays
        case continueAnyway
    }

    public enum Problem: Sendable, Equatable {
        case missing
        case unreachable
        case refused
        case invalid
        case other
    }

    public struct Step: Sendable, Equatable, Identifiable {
        public var kind: StepKind
        public var status: Status
        public var actions: [Action]
        public var problems: [Problem]

        public var id: StepKind { kind }

        public init(kind: StepKind, status: Status, actions: [Action], problems: [Problem]) {
            self.kind = kind
            self.status = status
            self.actions = actions
            self.problems = problems
        }
    }

    /// A change to the account's published relay list that MarmotKit prepared and will sign
    /// only after the user approves it.
    public struct Proposal: Sendable, Equatable {
        public var step: StepKind
        public var relays: [String]
        /// True when a relay that could hold a newer list did not answer.
        public var isInconclusive: Bool

        public init(step: StepKind, relays: [String], isInconclusive: Bool) {
            self.step = step
            self.relays = relays
            self.isInconclusive = isInconclusive
        }
    }

    /// What the search for the account's other installations found. None of the three proves
    /// that there is or is not another device.
    public enum OtherDevices: Sendable, Equatable {
        case noneFound
        case possible
        case unknown
    }

    public var accountID: String
    public var revision: UInt64
    public var recoveryEpoch: String?
    public var isReady: Bool
    public var steps: [Step]
    public var proposal: Proposal?
    public var otherDevices: OtherDevices?

    public init(
        accountID: String, revision: UInt64, recoveryEpoch: String?, isReady: Bool, steps: [Step],
        proposal: Proposal?, otherDevices: OtherDevices?
    ) {
        self.accountID = accountID
        self.revision = revision
        self.recoveryEpoch = recoveryEpoch
        self.isReady = isReady
        self.steps = steps
        self.proposal = proposal
        self.otherDevices = otherDevices
    }

    /// True when the checks stopped and wait for the user.
    public var needsUser: Bool {
        proposal != nil || steps.contains { $0.status == .needsInput || $0.status == .failed }
    }
}

public enum SignInCommand: Sendable, Equatable {
    case retry(SignInProgress.StepKind)
    case continueWithout(SignInProgress.StepKind)
    case useRecommendedRelays(SignInProgress.StepKind)
    case approveProposal
    case discardProposal
    case acknowledgeDeviceNotice
}
