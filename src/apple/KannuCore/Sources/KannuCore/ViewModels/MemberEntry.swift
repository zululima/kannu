import Foundation
import Observation

/// The list of people being added to a group, typed or pasted as npubs.
@MainActor
@Observable
public final class MemberEntry {
    public enum Problem: Sendable, Equatable {
        case notAKey
        case isYourself
        case alreadyListed
    }

    public var reference = ""
    public private(set) var members: [Member] = []
    public private(set) var problem: Problem?

    @ObservationIgnored private let account: Account
    @ObservationIgnored private let service: any ChatService

    public init(account: Account, service: any ChatService) {
        self.account = account
        self.service = service
    }

    public var hasPendingReference: Bool {
        !reference.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
    }

    /// Moves the typed reference into the list. False when it is not a key that can be added.
    @discardableResult
    public func add() async -> Bool {
        guard hasPendingReference else { return true }
        guard let member = try? await service.resolveMember(reference) else {
            problem = .notAKey
            return false
        }
        guard member.id != account.id else {
            problem = .isYourself
            return false
        }
        guard !members.contains(member) else {
            problem = .alreadyListed
            return false
        }
        members.append(member)
        reference = ""
        problem = nil
        return true
    }

    public func remove(_ member: Member) {
        members.removeAll { $0 == member }
    }
}
