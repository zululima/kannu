import Foundation

public enum CallLinkState: Sendable, Equatable {
    case connecting
    case connected
    case failed
}

public struct CallLinkUpdate: Sendable, Equatable {
    public let link: String
    public let state: CallLinkState

    public init(link: String, state: CallLinkState) {
        self.link = link
        self.state = state
    }
}

/// The media side of a voice room: one direct link per other device. `VoiceRoomModel` decides
/// which links exist and carries the session descriptions; the engine knows nothing of groups
/// or members. `WebRTCCallEngine` is the real one, tests use a fake.
public protocol CallEngine: Sendable {
    /// Asks for the microphone and starts capturing. Throws `KannuError.microphoneDenied`.
    func start() async throws
    /// Closes every link and releases the microphone.
    func stop() async
    func setMuted(_ muted: Bool) async

    /// Opens a link and returns its offer, complete with this device's network candidates.
    func offer(link: String) async throws -> String
    /// Opens a link from the other device's offer and returns the answer, complete as above.
    func answer(link: String, offer: String) async throws -> String
    func accept(answer: String, link: String) async throws
    func close(link: String) async

    /// Every change of a link's state, for one reader.
    func updates() async -> AsyncStream<CallLinkUpdate>
}
