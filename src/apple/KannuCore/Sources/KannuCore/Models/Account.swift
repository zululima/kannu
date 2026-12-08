import Foundation

public struct Account: Sendable, Identifiable, Equatable {
    /// The Nostr public key in hex.
    public let id: String
    /// What MarmotKit calls the account in every account-scoped call.
    public let reference: String
    public let npub: String
    public var displayName: String

    public init(id: String, reference: String, npub: String, displayName: String) {
        self.id = id
        self.reference = reference
        self.npub = npub
        self.displayName = displayName
    }
}

/// How far a new account's relay lists and first KeyPackage have been published. Nobody can
/// invite the account before `networkReady`.
public enum AccountSetupState: Sendable, Equatable {
    case initializing
    case localReady
    case publishing
    case networkReady
    case recoveryRequired
}

public struct Member: Sendable, Identifiable, Equatable {
    public let id: String
    public let npub: String

    public init(id: String, npub: String) {
        self.id = id
        self.npub = npub
    }
}

/// An account in a group, with the name its profile gives it.
public struct GroupMember: Sendable, Identifiable, Equatable {
    public let id: String
    public var displayName: String

    public init(id: String, displayName: String) {
        self.id = id
        self.displayName = displayName
    }
}

/// Whether an account named in a new group or an invitation could be added.
public struct MemberOutcome: Sendable, Identifiable, Equatable {
    public enum Status: Sendable, Equatable {
        case added
        /// The account has published no usable KeyPackage: it has not set up a Marmot app, or
        /// only an outdated one.
        case notReachable
        case needsAppUpdate
        case noInboxRelay
        /// The lookup ran out of time or relays, so nothing is known to be missing.
        case lookupIncomplete
    }

    public let id: String
    public let status: Status

    public init(id: String, status: Status) {
        self.id = id
        self.status = status
    }
}

public struct GroupCreation: Sendable, Equatable {
    /// Nil when members were named and none of them could be added: no group was created.
    public let groupID: String?
    public let outcomes: [MemberOutcome]

    public init(groupID: String?, outcomes: [MemberOutcome]) {
        self.groupID = groupID
        self.outcomes = outcomes
    }
}
