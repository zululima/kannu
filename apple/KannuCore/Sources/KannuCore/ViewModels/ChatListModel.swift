import Foundation
import Observation

@MainActor
@Observable
public final class ChatListModel {
    public let account: Account
    public private(set) var chats: [Chat] = []
    public private(set) var invitations: [Chat] = []
    public private(set) var isLoaded = false
    /// The invitation being accepted or declined.
    public private(set) var answering: String?
    public var error: KannuError?

    @ObservationIgnored private let service: any ChatService
    @ObservationIgnored private let retryInterval: Duration

    public init(account: Account, service: any ChatService, retryInterval: Duration = .seconds(1)) {
        self.account = account
        self.service = service
        self.retryInterval = retryInterval
    }

    /// Follows the account's chat list until the view goes away.
    public func observe() async {
        while !Task.isCancelled {
            do {
                for try await rows in try await service.chats(of: account) {
                    invitations = rows.filter(\.isInvitation)
                    chats = rows.filter { !$0.isInvitation }
                    isLoaded = true
                }
                return
            } catch KannuError.notReady {
                // MarmotKit is still preparing the list after a first start.
                try? await Task.sleep(for: retryInterval)
            } catch {
                self.error = SessionModel.kannuError(error)
                return
            }
        }
    }

    public func accept(_ invitation: Chat) async {
        await answer(invitation) { try await self.service.acceptInvitation(toGroup: invitation.id, account: self.account) }
    }

    public func decline(_ invitation: Chat) async {
        await answer(invitation) { try await self.service.declineInvitation(toGroup: invitation.id, account: self.account) }
    }

    private func answer(_ invitation: Chat, _ body: () async throws -> Void) async {
        guard answering == nil else { return }
        answering = invitation.id
        defer { answering = nil }
        do {
            try await body()
        } catch {
            self.error = SessionModel.kannuError(error)
        }
    }
}
