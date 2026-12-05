import Foundation

/// Something that happened in a group, as `ChatService.groupEvents()` delivers it. Chat text,
/// and later call keys, call signalling and location updates, all arrive as `message`.
public struct GroupEvent: Sendable, Equatable {
    public enum Payload: Sendable, Equatable {
        case message(GroupMessage)
        case joined
        case stateChanged
    }

    public let accountID: String
    public let groupID: String
    public let payload: Payload

    public init(accountID: String, groupID: String, payload: Payload) {
        self.accountID = accountID
        self.groupID = groupID
        self.payload = payload
    }
}

/// A decrypted event from a group member. `kind` 9 is chat text; any other kind is one the app
/// defined and sent with `ChatService.sendGroupEvent`.
public struct GroupMessage: Sendable, Identifiable, Equatable {
    public static let chatKind: UInt64 = 9

    public let id: String
    public let senderID: String
    public let kind: UInt64
    public let content: String
    public let tags: [[String]]
    public let sentAt: Date

    public init(id: String, senderID: String, kind: UInt64, content: String, tags: [[String]], sentAt: Date) {
        self.id = id
        self.senderID = senderID
        self.kind = kind
        self.content = content
        self.tags = tags
        self.sentAt = sentAt
    }
}
