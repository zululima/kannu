import Foundation

/// One device in a group's voice room. MarmotKit authenticates the account of an event's sender
/// and nothing about its device, so the session is the device's own claim: a random value it
/// picks at every join. Only a device of that account can use it.
public struct CallPeer: Sendable, Hashable, Comparable {
    public let accountID: String
    public let sessionID: String

    public init(accountID: String, sessionID: String) {
        self.accountID = accountID
        self.sessionID = sessionID
    }

    /// Byte order, account first, so every platform ranks two peers the same way.
    public static func < (left: CallPeer, right: CallPeer) -> Bool {
        if left.accountID != right.accountID {
            return left.accountID.utf8.lexicographicallyPrecedes(right.accountID.utf8)
        }
        return left.sessionID.utf8.lexicographicallyPrecedes(right.sessionID.utf8)
    }
}

/// The voice room's events as they travel in the group. src/docs/design.md has the spec the
/// other platforms implement.
public enum CallSignal: Sendable, Equatable {
    case join
    case leave
    case offer(to: CallPeer, link: String, sdp: String)
    case answer(to: CallPeer, link: String, sdp: String)

    public static let joinKind: UInt64 = 4810
    public static let leaveKind: UInt64 = 4811
    public static let offerKind: UInt64 = 4812
    public static let answerKind: UInt64 = 4813

    static let version = 1
    static let maxDescriptionBytes = 32_768

    public var kind: UInt64 {
        switch self {
        case .join: Self.joinKind
        case .leave: Self.leaveKind
        case .offer: Self.offerKind
        case .answer: Self.answerKind
        }
    }

    /// A new session or link identifier: 8 random bytes in lowercase hex.
    public static func randomID() -> String {
        var generator = SystemRandomNumberGenerator()
        return String(format: "%016llx", generator.next() as UInt64)
    }

    static func isID(_ text: String) -> Bool {
        text.utf8.count == 16 && text.utf8.allSatisfy { (48...57).contains($0) || (97...102).contains($0) }
    }

    public func content(session: String) -> String {
        var wire = Wire(v: Self.version, session: session)
        switch self {
        case .join, .leave: break
        case .offer(let to, let link, let sdp), .answer(let to, let link, let sdp):
            wire.to = Wire.Target(account: to.accountID, session: to.sessionID)
            wire.link = link
            wire.sdp = sdp
        }
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.sortedKeys, .withoutEscapingSlashes]
        return String(decoding: (try? encoder.encode(wire)) ?? Data(), as: UTF8.self)
    }

    /// Nil for another kind, another version or a malformed event.
    public static func parse(kind: UInt64, content: String) -> (session: String, signal: CallSignal)? {
        guard (joinKind...answerKind).contains(kind),
            let wire = try? JSONDecoder().decode(Wire.self, from: Data(content.utf8)),
            wire.v == version, isID(wire.session)
        else { return nil }
        switch kind {
        case joinKind: return (wire.session, .join)
        case leaveKind: return (wire.session, .leave)
        default:
            guard let to = wire.to, !to.account.isEmpty, isID(to.session), let link = wire.link, isID(link),
                let sdp = wire.sdp, !sdp.isEmpty, sdp.utf8.count <= maxDescriptionBytes
            else { return nil }
            let target = CallPeer(accountID: to.account, sessionID: to.session)
            return (wire.session, kind == offerKind ? .offer(to: target, link: link, sdp: sdp) : .answer(to: target, link: link, sdp: sdp))
        }
    }

    private struct Wire: Codable {
        struct Target: Codable {
            var account: String
            var session: String
        }

        var v: Int
        var session: String
        var to: Target?
        var link: String?
        var sdp: String?
    }
}
