import Foundation
import Observation

/// The voice rooms of one account on this device: the room it is in, its links to the other
/// devices there, and who was seen in the rooms it is not in. src/docs/design.md has the rules
/// as the spec every platform follows.
@MainActor
@Observable
public final class VoiceRoomModel {
    public struct Participant: Sendable, Identifiable, Equatable {
        public let id: CallPeer
        /// Nil when the group's member list has no name for the account.
        public var name: String?
        public var isOwnAccount: Bool
        /// Nil for a device seen in a room this device is not in.
        public var link: CallLinkState?
        /// Whether pictures of the device's screen arrive.
        public var isSharingScreen = false
    }

    public struct Timing: Sendable {
        /// A join, an offer or an answer older or newer than this by its sender's clock is
        /// not acted on.
        public var maxEventAge: TimeInterval
        /// A link that has not connected within this time has failed.
        public var connectTimeout: Duration

        public init(maxEventAge: TimeInterval = 60, connectTimeout: Duration = .seconds(30)) {
            self.maxEventAge = maxEventAge
            self.connectTimeout = connectTimeout
        }
    }

    public let account: Account
    public private(set) var joinedGroupID: String?
    public private(set) var isJoining = false
    public private(set) var isMuted = false
    /// Whether this device shows its screen to the room.
    public private(set) var isSharingScreen = false
    /// The other devices in the joined room.
    public private(set) var participants: [Participant] = []
    /// The device whose screen is shown: the first in `participants` that shares one.
    public private(set) var shownScreen: CallPeer?
    /// By group, the devices seen joining a room this device is not in. Only a hint: a device
    /// that dropped out without leaving stays listed.
    public private(set) var seen: [String: [Participant]] = [:]
    public var error: KannuError?

    private struct Link {
        enum Phase { case offering, answering, established }

        /// What the two devices call the link in their events. The offering device picked it.
        let id: String
        /// What the engine calls it. Never taken from an event, so no member can aim at
        /// another member's link.
        let engineID = UUID().uuidString
        var phase: Phase
        var state = CallLinkState.connecting
        var hasConnected = false
        var screenIsOn = false
    }

    @ObservationIgnored private let service: any ChatService
    @ObservationIgnored private let engine: any CallEngine
    @ObservationIgnored private let timing: Timing
    @ObservationIgnored private let now: @Sendable () -> Date
    @ObservationIgnored private let makeID: @Sendable () -> String
    @ObservationIgnored private var session: String?
    @ObservationIgnored private var ownSessions: Set<String> = []
    @ObservationIgnored private var links: [CallPeer: Link] = [:]
    @ObservationIgnored private var hints: [String: Set<CallPeer>] = [:]
    /// Devices that said they left. A join of theirs that arrives late is not acted on.
    @ObservationIgnored private var gone: Set<CallPeer> = []
    @ObservationIgnored private var members: [String: [String: GroupMember]] = [:]
    @ObservationIgnored private var isStartingScreenShare = false

    public init(
        account: Account, service: any ChatService, engine: any CallEngine = WebRTCCallEngine(),
        timing: Timing = Timing(),
        now: @escaping @Sendable () -> Date = { Date() },
        makeID: @escaping @Sendable () -> String = CallSignal.randomID
    ) {
        self.account = account
        self.service = service
        self.engine = engine
        self.timing = timing
        self.now = now
        self.makeID = makeID
    }

    /// Follows the groups' events and the engine until the view goes away, then leaves the room.
    public func observe() async {
        await withTaskGroup(of: Void.self) { group in
            group.addTask {
                for await event in await self.service.groupEvents() { await self.handle(event) }
            }
            group.addTask {
                for await update in await self.engine.updates() { await self.apply(update) }
            }
            group.addTask {
                for await update in await self.engine.screenUpdates() { await self.apply(update) }
            }
        }
        await leave()
    }

    public func join(groupID: String) async {
        guard !isJoining, joinedGroupID != groupID else { return }
        isJoining = true
        defer { isJoining = false }
        await leave()
        do {
            members[groupID] = try await memberList(of: groupID)
            try await engine.start()
        } catch {
            CallLog.note("join failed before sending: \(error)")
            self.error = SessionModel.kannuError(error)
            return
        }
        let sessionID = makeID()
        ownSessions.insert(sessionID)
        session = sessionID
        joinedGroupID = groupID
        hints[groupID] = nil
        publish()
        do {
            try await send(.join, session: sessionID, toGroup: groupID)
        } catch {
            await leave()
            self.error = SessionModel.kannuError(error)
        }
    }

    public func leave() async {
        guard let groupID = joinedGroupID, let sessionID = session else { return }
        let connected = links.filter { $0.value.state == .connected }.map(\.key)
        endRoom()
        hints[groupID] = Set(connected)
        publish()
        await engine.stop()
        try? await send(.leave, session: sessionID, toGroup: groupID)
    }

    public func setMuted(_ muted: Bool) async {
        guard joinedGroupID != nil else { return }
        isMuted = muted
        await engine.setMuted(muted)
    }

    public var canShareScreen: Bool { engine.canShareScreen }

    public func startScreenShare() async {
        guard joinedGroupID != nil, canShareScreen, !isSharingScreen, !isStartingScreenShare else { return }
        isStartingScreenShare = true
        defer { isStartingScreenShare = false }
        do {
            // The engine answers false too when the room was left while the person picked.
            isSharingScreen = try await engine.startScreenShare()
            CallLog.note("sharing the screen: \(isSharingScreen)")
        } catch {
            CallLog.note("sharing the screen failed: \(error)")
            self.error = SessionModel.kannuError(error)
        }
    }

    public func stopScreenShare() async {
        guard isSharingScreen else { return }
        isSharingScreen = false
        await engine.stopScreenShare()
    }

    /// The pictures of a device's screen, for a view to draw. Ends when the link to it closes.
    public func screenFrames(of peer: CallPeer) async -> AsyncStream<ScreenFrame> {
        guard let link = links[peer] else { return AsyncStream { $0.finish() } }
        return await engine.screenFrames(link: link.engineID)
    }

    // MARK: Events from the group

    private func handle(_ event: GroupEvent) async {
        guard event.accountID == account.id else { return }
        let groupID = event.groupID
        switch event.payload {
        case .joined, .stateChanged:
            guard members[groupID] != nil, let list = try? await memberList(of: groupID) else { return }
            members[groupID] = list
            await dropNonMembers(of: groupID)
        case .message(let message):
            guard let (sessionID, signal) = CallSignal.parse(kind: message.kind, content: message.content)
            else { return }
            let peer = CallPeer(accountID: message.senderID, sessionID: sessionID)
            // MarmotKit may hand a device its own events back.
            if peer.accountID == account.id, ownSessions.contains(sessionID) { return }
            let age = Int(now().timeIntervalSince(message.sentAt))
            CallLog.note("got \(signal.kind) from \(peer.accountID.prefix(8))/\(sessionID), \(age) s old")
            guard await isMember(peer.accountID, of: groupID) else {
                CallLog.note("dropped: \(peer.accountID.prefix(8)) is not a member")
                return
            }
            receive(signal, from: peer, inGroup: groupID, sentAt: message.sentAt)
        }
    }

    private func receive(_ signal: CallSignal, from peer: CallPeer, inGroup groupID: String, sentAt: Date) {
        if signal == .leave {
            gone.insert(peer)
            hints[groupID]?.remove(peer)
            if groupID == joinedGroupID { closeLink(to: peer) }
            publish()
            return
        }
        guard abs(now().timeIntervalSince(sentAt)) <= timing.maxEventAge, !gone.contains(peer) else {
            CallLog.note("dropped: too old, or its sender has left")
            return
        }
        guard groupID == joinedGroupID, let session else {
            hints[groupID, default: []].insert(peer)
            publish()
            return
        }
        let me = CallPeer(accountID: account.id, sessionID: session)
        switch signal {
        case .offer(let to, let link, let sdp) where to == me:
            receiveOffer(sdp, link: link, from: peer, me: me)
        case .answer(let to, let link, let sdp) where to == me:
            receiveAnswer(sdp, link: link, from: peer)
        default:
            break
        }
        // Any fresh event shows its sender is in the room, also when its join never arrived.
        if links[peer] == nil { startOffer(to: peer) }
    }

    private func startOffer(to peer: CallPeer) {
        let link = Link(id: makeID(), phase: .offering)
        open(link, to: peer)
        negotiate(link, with: peer) { engine in
            let sdp = try await engine.offer(link: link.engineID)
            return .offer(to: peer, link: link.id, sdp: sdp)
        }
    }

    private func receiveOffer(_ sdp: String, link id: String, from peer: CallPeer, me: CallPeer) {
        if let existing = links[peer] {
            if existing.id == id { return }
            // Both devices offered. The offer of the lower one stands while it can still be answered.
            if existing.phase == .offering, existing.state != .failed, me < peer { return }
            closeLink(to: peer)
        }
        let link = Link(id: id, phase: .answering)
        open(link, to: peer)
        negotiate(link, with: peer) { engine in
            let answer = try await engine.answer(link: link.engineID, offer: sdp)
            return .answer(to: peer, link: id, sdp: answer)
        }
    }

    private func receiveAnswer(_ sdp: String, link id: String, from peer: CallPeer) {
        guard let link = links[peer], link.id == id, link.phase == .offering else { return }
        links[peer]?.phase = .established
        Task {
            do {
                try await engine.accept(answer: sdp, link: link.engineID)
            } catch {
                fail(link)
            }
        }
    }

    private func open(_ link: Link, to peer: CallPeer) {
        links[peer] = link
        publish()
        Task {
            try? await Task.sleep(for: timing.connectTimeout)
            if let current = links[peer], current.engineID == link.engineID, !current.hasConnected { fail(link) }
        }
    }

    /// Asks the engine for the link's description and sends it, unless the link was closed or
    /// replaced while the engine gathered its candidates.
    private func negotiate(
        _ link: Link, with peer: CallPeer, _ describe: @escaping @Sendable (any CallEngine) async throws -> CallSignal
    ) {
        guard let groupID = joinedGroupID, let session else { return }
        Task {
            do {
                let signal = try await describe(engine)
                guard links[peer]?.engineID == link.engineID else { return }
                try await send(signal, session: session, toGroup: groupID)
                if links[peer]?.engineID == link.engineID, link.phase == .answering {
                    links[peer]?.phase = .established
                }
            } catch {
                CallLog.note("link to \(peer.accountID.prefix(8)) failed while negotiating: \(error)")
                fail(link)
            }
        }
    }

    // MARK: Links

    private func apply(_ update: CallLinkUpdate) {
        guard let peer = links.first(where: { $0.value.engineID == update.link })?.key else { return }
        links[peer]?.state = update.state
        CallLog.note("link to \(peer.accountID.prefix(8)) is \(update.state)")
        if update.state == .connected { links[peer]?.hasConnected = true }
        publish()
    }

    private func apply(_ update: CallScreenUpdate) {
        switch update {
        case .screen(let link, let isOn):
            guard let peer = links.first(where: { $0.value.engineID == link })?.key else { return }
            links[peer]?.screenIsOn = isOn
            CallLog.note("screen of \(peer.accountID.prefix(8)) is \(isOn ? "on" : "off")")
            publish()
        case .shareEnded:
            isSharingScreen = false
            CallLog.note("the share ended by itself")
        }
    }

    private func fail(_ link: Link) {
        guard let peer = links.first(where: { $0.value.engineID == link.engineID })?.key else { return }
        links[peer]?.state = .failed
        links[peer]?.screenIsOn = false
        CallLog.note("link to \(peer.accountID.prefix(8)) failed")
        publish()
        Task { await engine.close(link: link.engineID) }
    }

    private func closeLink(to peer: CallPeer) {
        guard let link = links.removeValue(forKey: peer) else { return }
        Task { await engine.close(link: link.engineID) }
    }

    private func endRoom() {
        joinedGroupID = nil
        session = nil
        links = [:]
        isMuted = false
        isSharingScreen = false
    }

    // MARK: Members

    private func memberList(of groupID: String) async throws -> [String: GroupMember] {
        let list = try await service.members(ofGroup: groupID, account: account)
        return Dictionary(list.map { ($0.id, $0) }, uniquingKeysWith: { first, _ in first })
    }

    private func isMember(_ accountID: String, of groupID: String) async -> Bool {
        if members[groupID]?[accountID] != nil { return true }
        guard let list = try? await memberList(of: groupID) else { return false }
        members[groupID] = list
        return list[accountID] != nil
    }

    private func dropNonMembers(of groupID: String) async {
        guard let current = members[groupID] else { return }
        hints[groupID] = hints[groupID]?.filter { current[$0.accountID] != nil }
        if groupID == joinedGroupID {
            if current[account.id] == nil {
                // Removed from the group: nothing this device sends would reach it any more.
                endRoom()
                await engine.stop()
            } else {
                for peer in links.keys where current[peer.accountID] == nil { closeLink(to: peer) }
            }
        }
        publish()
    }

    // MARK: Helpers

    private func send(_ signal: CallSignal, session: String, toGroup groupID: String) async throws {
        let content = signal.content(session: session)
        do {
            try await service.sendGroupEvent(
                kind: signal.kind, content: content, tags: [], toGroup: groupID, account: account)
            CallLog.note("sent \(signal.kind) as \(session), \(content.utf8.count) bytes")
        } catch {
            CallLog.note("sending \(signal.kind) failed: \(error)")
            throw error
        }
    }

    private func publish() {
        participants = links.map { peer, link in
            var participant = participant(peer, inGroup: joinedGroupID, link: link.state)
            participant.isSharingScreen = link.screenIsOn
            return participant
        }.sorted(by: Self.inOrder)
        shownScreen = participants.first(where: \.isSharingScreen)?.id
        var seen: [String: [Participant]] = [:]
        for (groupID, peers) in hints where !peers.isEmpty {
            seen[groupID] = peers.map { participant($0, inGroup: groupID, link: nil) }.sorted(by: Self.inOrder)
        }
        self.seen = seen
    }

    private func participant(_ peer: CallPeer, inGroup groupID: String?, link: CallLinkState?) -> Participant {
        Participant(
            id: peer, name: groupID.flatMap { members[$0]?[peer.accountID]?.displayName },
            isOwnAccount: peer.accountID == account.id, link: link)
    }

    private static func inOrder(_ left: Participant, _ right: Participant) -> Bool {
        (left.name ?? "", left.id) < (right.name ?? "", right.id)
    }
}
