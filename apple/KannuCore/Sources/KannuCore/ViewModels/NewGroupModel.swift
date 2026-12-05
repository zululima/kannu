import Foundation
import Observation

@MainActor
@Observable
public final class NewGroupModel {
    public var name = ""
    public let entry: MemberEntry
    public private(set) var isCreating = false
    /// Set once the group exists.
    public private(set) var createdGroupID: String?
    /// The named accounts that could not be added, after a try.
    public private(set) var notAdded: [MemberOutcome] = []
    public var error: KannuError?

    @ObservationIgnored private let account: Account
    @ObservationIgnored private let service: any ChatService

    public init(account: Account, service: any ChatService) {
        self.account = account
        self.service = service
        entry = MemberEntry(account: account, service: service)
    }

    public var canCreate: Bool {
        !isCreating && !name.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
    }

    public func create() async {
        guard canCreate, await entry.add() else { return }
        isCreating = true
        defer { isCreating = false }
        do {
            let creation = try await service.createGroup(
                named: name.trimmingCharacters(in: .whitespacesAndNewlines), members: entry.members,
                account: account)
            notAdded = creation.outcomes.filter { $0.status != .added }
            createdGroupID = creation.groupID
        } catch {
            self.error = SessionModel.kannuError(error)
        }
    }
}

@MainActor
@Observable
public final class InviteModel {
    public let entry: MemberEntry
    public private(set) var isInviting = false
    public private(set) var isDone = false
    public private(set) var notAdded: [MemberOutcome] = []
    public var error: KannuError?

    @ObservationIgnored private let account: Account
    @ObservationIgnored private let groupID: String
    @ObservationIgnored private let service: any ChatService

    public init(account: Account, groupID: String, service: any ChatService) {
        self.account = account
        self.groupID = groupID
        self.service = service
        entry = MemberEntry(account: account, service: service)
    }

    public var canInvite: Bool {
        !isInviting && (!entry.members.isEmpty || entry.hasPendingReference)
    }

    public func invite() async {
        guard canInvite, await entry.add(), !entry.members.isEmpty else { return }
        isInviting = true
        defer { isInviting = false }
        do {
            let outcomes = try await service.invite(entry.members, toGroup: groupID, account: account)
            notAdded = outcomes.filter { $0.status != .added }
            isDone = notAdded.isEmpty
        } catch {
            self.error = SessionModel.kannuError(error)
        }
    }
}
