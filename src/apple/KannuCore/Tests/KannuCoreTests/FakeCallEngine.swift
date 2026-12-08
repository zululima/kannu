import Foundation
@testable import KannuCore

/// A call engine that connects nothing and records what it was asked. Its descriptions are
/// "offer:" and "answer:" followed by the engine's name for the link.
actor FakeCallEngine: CallEngine {
    private(set) var startCount = 0
    private(set) var stopCount = 0
    private(set) var isMuted = false
    private(set) var offered: [String] = []
    private(set) var answered: [(link: String, offer: String)] = []
    private(set) var accepted: [(link: String, answer: String)] = []
    private(set) var closed: [String] = []
    var startFailure: KannuError?
    nonisolated let canShareScreen: Bool
    /// What the person does in the picker: true picks something, false nothing.
    var picks = true
    var shareFailure: KannuError?
    private(set) var isSharingScreen = false
    private(set) var shareStarts = 0
    private(set) var shareStops = 0

    private var feeds: [AsyncStream<CallLinkUpdate>.Continuation] = []
    private var screenFeeds: [AsyncStream<CallScreenUpdate>.Continuation] = []
    private var pictureFeeds: [String: [AsyncStream<ScreenFrame>.Continuation]] = [:]

    init(canShareScreen: Bool = true) {
        self.canShareScreen = canShareScreen
    }

    func set(startFailure: KannuError?) { self.startFailure = startFailure }
    func emit(_ state: CallLinkState, on link: String) {
        feeds.forEach { $0.yield(CallLinkUpdate(link: link, state: state)) }
    }
    var openFeeds: Int { feeds.count }
    func set(picks: Bool) { self.picks = picks }
    func set(shareFailure: KannuError?) { self.shareFailure = shareFailure }
    func emit(_ update: CallScreenUpdate) {
        if update == .shareEnded { isSharingScreen = false }
        screenFeeds.forEach { $0.yield(update) }
    }
    func emit(_ picture: ScreenFrame, on link: String) {
        pictureFeeds[link]?.forEach { $0.yield(picture) }
    }
    var openScreenFeeds: Int { screenFeeds.count }

    func start() async throws {
        if let startFailure { throw startFailure }
        startCount += 1
    }

    func stop() async {
        stopCount += 1
        isSharingScreen = false
    }
    func setMuted(_ muted: Bool) async { isMuted = muted }

    func offer(link: String) async throws -> String {
        offered.append(link)
        return "offer:\(link)"
    }

    func answer(link: String, offer: String) async throws -> String {
        answered.append((link, offer))
        return "answer:\(link)"
    }

    func accept(answer: String, link: String) async throws { accepted.append((link, answer)) }
    func close(link: String) async { closed.append(link) }

    func updates() async -> AsyncStream<CallLinkUpdate> {
        AsyncStream { feeds.append($0) }
    }

    func startScreenShare() async throws -> Bool {
        shareStarts += 1
        if let shareFailure { throw shareFailure }
        isSharingScreen = picks
        return picks
    }

    func stopScreenShare() async {
        shareStops += 1
        isSharingScreen = false
    }

    func screenUpdates() async -> AsyncStream<CallScreenUpdate> {
        AsyncStream { screenFeeds.append($0) }
    }

    func screenFrames(link: String) async -> AsyncStream<ScreenFrame> {
        AsyncStream { pictureFeeds[link, default: []].append($0) }
    }
}
