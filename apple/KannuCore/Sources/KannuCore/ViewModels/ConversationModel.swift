import Foundation
import Observation

@MainActor
@Observable
public final class ConversationModel {
    public let account: Account
    public let groupID: String
    public private(set) var conversation: Conversation?
    public var draft = ""
    public var error: KannuError?

    @ObservationIgnored private let service: any ChatService
    @ObservationIgnored private let retryInterval: Duration
    @ObservationIgnored private var lastMarkedRead: String?

    public init(
        account: Account, groupID: String, service: any ChatService, retryInterval: Duration = .seconds(1)
    ) {
        self.account = account
        self.groupID = groupID
        self.service = service
        self.retryInterval = retryInterval
    }

    public var canSend: Bool {
        conversation?.canSend == true && !draft.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
    }

    /// Follows the chat until the view goes away.
    public func observe() async {
        while !Task.isCancelled {
            do {
                for try await update in try await service.conversation(inGroup: groupID, account: account) {
                    conversation = update
                }
                return
            } catch KannuError.notReady {
                try? await Task.sleep(for: retryInterval)
            } catch {
                self.error = SessionModel.kannuError(error)
                return
            }
        }
    }

    public func send() async {
        guard canSend else { return }
        let text = draft.trimmingCharacters(in: .whitespacesAndNewlines)
        draft = ""
        do {
            try await service.sendText(text, toGroup: groupID, account: account)
        } catch {
            if draft.isEmpty { draft = text }
            self.error = SessionModel.kannuError(error)
        }
    }

    /// Call when a message scrolls into view. Only the newest message moves the read marker,
    /// so reading old history marks nothing.
    public func appeared(_ message: ChatMessage) async {
        guard case .text = message.content, message.id == conversation?.messages.last?.id,
            message.id != lastMarkedRead
        else { return }
        lastMarkedRead = message.id
        try? await service.markRead(messageID: message.id, inGroup: groupID, account: account)
    }
}
