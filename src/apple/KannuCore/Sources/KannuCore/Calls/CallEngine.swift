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

public enum CallScreenUpdate: Sendable, Equatable {
    /// Pictures of the other device's screen began to arrive on a link, or stopped.
    case screen(link: String, isOn: Bool)
    /// This device's own share ended without `stopScreenShare`: the person stopped it in the
    /// system, or what was shared went away.
    case shareEnded
}

/// The media side of a voice room: one direct link per other device. `VoiceRoomModel` decides
/// which links exist and carries the session descriptions; the engine knows nothing of groups
/// or members. `WebRTCCallEngine` is the real one, tests use a fake.
public protocol CallEngine: Sendable {
    /// Asks for the microphone and starts capturing. Throws `KannuError.microphoneDenied`.
    func start() async throws
    /// Closes every link, ends this device's share and releases the microphone.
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

    /// Whether this device can show its screen to the others.
    var canShareScreen: Bool { get }
    /// Lets the person pick what to share, then sends it on every link, those opened later
    /// too. False when they picked nothing.
    func startScreenShare() async throws -> Bool
    func stopScreenShare() async
    /// Whose screen is on and the end of this device's own share, for one reader.
    func screenUpdates() async -> AsyncStream<CallScreenUpdate>
    /// The pictures of the screen a link carries, the newest only for a reader that falls
    /// behind. Ends when the link closes.
    func screenFrames(link: String) async -> AsyncStream<ScreenFrame>
}
