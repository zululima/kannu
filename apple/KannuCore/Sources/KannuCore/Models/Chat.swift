import Foundation

public enum ChatTitle: Sendable, Equatable {
    case named(String)
    case unnamedGroup(memberCount: Int?)
    case unavailable
}

public struct Chat: Sendable, Identifiable, Equatable {
    public struct Preview: Sendable, Equatable {
        public var senderName: String?
        public var isOwn: Bool
        public var content: ChatMessage.Content
        public var sentAt: Date

        public init(senderName: String?, isOwn: Bool, content: ChatMessage.Content, sentAt: Date) {
            self.senderName = senderName
            self.isOwn = isOwn
            self.content = content
            self.sentAt = sentAt
        }
    }

    /// The MLS group id in hex.
    public let id: String
    public var title: ChatTitle
    /// True until the invited account accepts or declines.
    public var isInvitation: Bool
    public var preview: Preview?
    public var unreadCount: Int
    public var lastActivity: Date

    public init(
        id: String, title: ChatTitle, isInvitation: Bool, preview: Preview?, unreadCount: Int,
        lastActivity: Date
    ) {
        self.id = id
        self.title = title
        self.isInvitation = isInvitation
        self.preview = preview
        self.unreadCount = unreadCount
        self.lastActivity = lastActivity
    }
}

public struct ChatMessage: Sendable, Identifiable, Equatable {
    public enum Content: Sendable, Equatable {
        case text(String)
        case system(SystemEvent)
        case deleted
    }

    public struct SystemEvent: Sendable, Equatable {
        public enum Kind: Sendable, Equatable {
            case memberAdded
            case memberRemoved
            case memberLeft
            case groupRenamed
            case other
        }

        public var kind: Kind
        public var actorName: String?
        public var subjectName: String?
        public var groupName: String?

        public init(kind: Kind, actorName: String?, subjectName: String?, groupName: String?) {
            self.kind = kind
            self.actorName = actorName
            self.subjectName = subjectName
            self.groupName = groupName
        }
    }

    public enum Delivery: Sendable, Equatable {
        /// Accepted on this device, not yet stored by a relay.
        case pending
        /// A relay stored it. Says nothing about who has read it.
        case sent
        case failed
    }

    public let id: String
    public var senderID: String
    public var senderName: String
    public var isOwn: Bool
    public var content: Content
    public var sentAt: Date
    /// Nil for messages other people sent.
    public var delivery: Delivery?

    public init(
        id: String, senderID: String, senderName: String, isOwn: Bool, content: Content, sentAt: Date,
        delivery: Delivery?
    ) {
        self.id = id
        self.senderID = senderID
        self.senderName = senderName
        self.isOwn = isOwn
        self.content = content
        self.sentAt = sentAt
        self.delivery = delivery
    }
}

/// One open chat as MarmotKit prepared it: every update replaces the whole value.
public struct Conversation: Sendable, Equatable {
    public var title: ChatTitle
    public var memberCount: Int?
    public var messages: [ChatMessage]
    public var isInvitation: Bool
    /// False until MarmotKit has caught up with the group, and after leaving it.
    public var canSend: Bool
    public var canInvite: Bool

    public init(
        title: ChatTitle, memberCount: Int?, messages: [ChatMessage], isInvitation: Bool, canSend: Bool,
        canInvite: Bool
    ) {
        self.title = title
        self.memberCount = memberCount
        self.messages = messages
        self.isInvitation = isInvitation
        self.canSend = canSend
        self.canInvite = canInvite
    }
}
