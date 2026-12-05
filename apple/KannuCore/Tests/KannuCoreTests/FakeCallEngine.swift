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

    private var feeds: [AsyncStream<CallLinkUpdate>.Continuation] = []

    func set(startFailure: KannuError?) { self.startFailure = startFailure }
    func emit(_ state: CallLinkState, on link: String) {
        feeds.forEach { $0.yield(CallLinkUpdate(link: link, state: state)) }
    }
    var openFeeds: Int { feeds.count }

    func start() async throws {
        if let startFailure { throw startFailure }
        startCount += 1
    }

    func stop() async { stopCount += 1 }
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
}
