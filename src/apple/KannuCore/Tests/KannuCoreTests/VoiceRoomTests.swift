import Foundation
import Testing

@testable import KannuCore

/// The voice room's rules, against a fake engine and a fake group. Alice ranks below Bob and
/// Bob below Carol, as their account names do.
@MainActor
@Suite struct VoiceRoomTests {
    static let group = "group"
    static let bob = CallPeer(accountID: "bob", sessionID: "00000000000000b0")
    static let carol = CallPeer(accountID: "carol", sessionID: "00000000000000c0")

    @Test func aDeviceInTheRoomOffersToTheOneThatJoins() async throws {
        let room = try await Room(joined: true)
        #expect(await room.service.sentEvents.map(\.kind) == [CallSignal.joinKind])
        #expect(await room.engine.startCount == 1)

        await room.receive(.join, from: Self.bob)
        let offer = try #require(await room.sent(CallSignal.offerKind))
        guard case .offer(let to, let link, let sdp) = offer.signal else { throw Unexpected() }
        #expect(to == Self.bob)
        #expect(offer.session == room.me.sessionID)
        let engineLink = try #require(await room.engine.offered.first)
        #expect(sdp == "offer:\(engineLink)")
        #expect(room.model.participants.map(\.link) == [.connecting])
        #expect(room.model.participants.first?.name == "Bob")

        await room.receive(.answer(to: room.me, link: link, sdp: "bob's answer"), from: Self.bob)
        #expect(await eventually { await room.engine.accepted.count == 1 })
        #expect(await room.engine.accepted.first?.answer == "bob's answer")
        #expect(await room.engine.accepted.first?.link == engineLink)

        await room.engine.emit(.connected, on: engineLink)
        #expect(await eventually { room.model.participants.map(\.link) == [.connected] })
    }

    @Test func theDeviceThatJoinsAnswersAnOffer() async throws {
        let room = try await Room(joined: true)
        await room.receive(.offer(to: room.me, link: "00000000000000f1", sdp: "bob's offer"), from: Self.bob)
        let answer = try #require(await room.sent(CallSignal.answerKind))
        let engineLink = try #require(await room.engine.answered.first?.link)
        #expect(answer.signal == .answer(to: Self.bob, link: "00000000000000f1", sdp: "answer:\(engineLink)"))
        #expect(await room.engine.answered.first?.offer == "bob's offer")
        #expect(await room.engine.offered.isEmpty)

        // A relay may deliver the same event twice.
        await room.receive(.offer(to: room.me, link: "00000000000000f1", sdp: "bob's offer"), from: Self.bob)
        await room.settle()
        #expect(await room.engine.answered.count == 1)
    }

    @Test func whenBothOfferTheLowerDevicesOfferStands() async throws {
        // Alice ranks below Bob: her offer stands and his is dropped.
        let alice = try await Room(joined: true)
        await alice.receive(.join, from: Self.bob)
        let offer = try #require(await alice.sent(CallSignal.offerKind))
        await alice.receive(.offer(to: alice.me, link: "00000000000000f1", sdp: "bob's offer"), from: Self.bob)
        await alice.settle()
        #expect(await alice.engine.answered.isEmpty)
        #expect(await alice.engine.closed.isEmpty)
        guard case .offer(_, let link, _) = offer.signal else { throw Unexpected() }
        await alice.receive(.answer(to: alice.me, link: link, sdp: "bob's answer"), from: Self.bob)
        #expect(await eventually { await alice.engine.accepted.count == 1 })

        // Carol ranks above Bob: she drops her own offer and answers his.
        let carol = try await Room(account: "carol", joined: true)
        await carol.receive(.join, from: Self.bob)
        _ = try #require(await carol.sent(CallSignal.offerKind))
        let dropped = try #require(await carol.engine.offered.first)
        await carol.receive(.offer(to: carol.me, link: "00000000000000f2", sdp: "bob's offer"), from: Self.bob)
        let answer = try #require(await carol.sent(CallSignal.answerKind))
        guard case .answer(let to, let answered, _) = answer.signal else { throw Unexpected() }
        #expect(to == Self.bob)
        #expect(answered == "00000000000000f2")
        #expect(await carol.engine.closed == [dropped])
        #expect(carol.model.participants.count == 1)

        // Bob's answer to the offer Carol dropped changes nothing.
        guard case .offer(_, let stale, _) = try #require(await carol.sent(CallSignal.offerKind)).signal
        else { throw Unexpected() }
        await carol.receive(.answer(to: carol.me, link: stale, sdp: "late"), from: Self.bob)
        await carol.settle()
        #expect(await carol.engine.accepted.isEmpty)
    }

    @Test func staleEventsStartNothing() async throws {
        let room = try await Room(joined: true)
        await room.receive(.join, from: Self.bob, sentAt: room.now.addingTimeInterval(-2 * 3600))
        await room.receive(.join, from: Self.carol, sentAt: room.now.addingTimeInterval(2 * 3600))
        await room.receive(
            .offer(to: room.me, link: "00000000000000f1", sdp: "old"), from: Self.bob,
            sentAt: room.now.addingTimeInterval(-61))
        await room.settle()
        #expect(await room.engine.offered.isEmpty)
        #expect(await room.engine.answered.isEmpty)
        #expect(room.model.participants.isEmpty)

        // A device that was offline hears hours later that a room was joined.
        let outside = try await Room(joined: false)
        await outside.receive(.join, from: Self.bob, sentAt: outside.now.addingTimeInterval(-2 * 3600))
        await outside.settle()
        #expect(outside.model.seen.isEmpty)

        await room.receive(.join, from: Self.bob, sentAt: room.now.addingTimeInterval(-59))
        #expect(await eventually { await room.engine.offered.count == 1 })
    }

    @Test func aDeviceThatLeavesIsDroppedAndItsLateJoinIgnored() async throws {
        let room = try await Room(joined: true)
        await room.receive(.join, from: Self.bob)
        #expect(await eventually { await room.engine.offered.count == 1 })
        let engineLink = try #require(await room.engine.offered.first)

        await room.receive(.leave, from: Self.bob)
        #expect(await eventually { await room.engine.closed == [engineLink] })
        #expect(room.model.participants.isEmpty)

        // Relays keep no order: the join may arrive after the leave.
        await room.receive(.join, from: Self.bob)
        await room.settle()
        #expect(await room.engine.offered.count == 1)

        // The same account joining again does so as a new session.
        await room.receive(.join, from: CallPeer(accountID: "bob", sessionID: "00000000000000b1"))
        #expect(await eventually { await room.engine.offered.count == 2 })
    }

    @Test func eventsFromOutsideTheGroupAreIgnored() async throws {
        let room = try await Room(joined: true)
        let mallory = CallPeer(accountID: "mallory", sessionID: "00000000000000e0")
        await room.receive(.join, from: mallory)
        await room.receive(.offer(to: room.me, link: "00000000000000f1", sdp: "mallory's offer"), from: mallory)
        await room.settle()
        #expect(await room.engine.offered.isEmpty)
        #expect(await room.engine.answered.isEmpty)
        #expect(room.model.participants.isEmpty)

        let outside = try await Room(joined: false)
        await outside.receive(.join, from: mallory)
        await outside.settle()
        #expect(outside.model.seen.isEmpty)
    }

    @Test func aMemberRemovedFromTheGroupLosesItsLink() async throws {
        let room = try await Room(joined: true)
        await room.receive(.join, from: Self.bob)
        await room.receive(.join, from: Self.carol)
        #expect(await eventually { await room.engine.offered.count == 2 })
        #expect(room.model.participants.map(\.id) == [Self.bob, Self.carol])

        await room.service.set(members: ["alice", "carol"], ofGroup: Self.group)
        await room.service.push(
            event: GroupEvent(accountID: "alice", groupID: Self.group, payload: .stateChanged))
        #expect(await eventually { room.model.participants.map(\.id) == [Self.carol] })
        #expect(await eventually { await room.engine.closed.count == 1 })

        // Removed itself, the device ends its call and sends nothing more to the group.
        await room.service.set(members: ["carol"], ofGroup: Self.group)
        await room.service.push(
            event: GroupEvent(accountID: "alice", groupID: Self.group, payload: .stateChanged))
        #expect(await eventually { room.model.joinedGroupID == nil })
        #expect(await room.engine.stopCount == 1)
        #expect(await room.service.sentEvents.contains { $0.kind == CallSignal.leaveKind } == false)
    }

    @Test func twoDevicesOfOneAccountLinkLikeAnyTwoDevices() async throws {
        let room = try await Room(joined: true)
        // MarmotKit handing the device its own join back starts nothing.
        await room.receive(.join, from: room.me)
        await room.settle()
        #expect(await room.engine.offered.isEmpty)

        let phone = CallPeer(accountID: "alice", sessionID: "00000000000000a9")
        await room.receive(.join, from: phone)
        let offer = try #require(await room.sent(CallSignal.offerKind))
        guard case .offer(let to, _, _) = offer.signal else { throw Unexpected() }
        #expect(to == phone)
        #expect(room.model.participants.map(\.isOwnAccount) == [true])

        // An offer for the phone is not this device's to answer.
        await room.receive(.offer(to: phone, link: "00000000000000f1", sdp: "for the phone"), from: Self.bob)
        await room.settle()
        #expect(await room.engine.answered.isEmpty)
    }

    @Test func anAnswerCountsOnlyFromTheDeviceThatWasOffered() async throws {
        let room = try await Room(joined: true)
        await room.receive(.join, from: Self.bob)
        guard case .offer(_, let link, _) = try #require(await room.sent(CallSignal.offerKind)).signal
        else { throw Unexpected() }

        await room.receive(.answer(to: room.me, link: link, sdp: "carol's answer"), from: Self.carol)
        await room.receive(
            .answer(to: room.me, link: link, sdp: "another session"),
            from: CallPeer(accountID: "bob", sessionID: "00000000000000b7"))
        await room.settle()
        #expect(await room.engine.accepted.isEmpty)

        await room.receive(.answer(to: room.me, link: link, sdp: "bob's answer"), from: Self.bob)
        #expect(await eventually { await room.engine.accepted.map(\.answer) == ["bob's answer"] })
    }

    @Test func anyFreshEventShowsItsSenderIsInTheRoom() async throws {
        // Bob's join never arrived, his answer to Carol did.
        let room = try await Room(joined: true)
        await room.receive(.answer(to: Self.carol, link: "00000000000000f1", sdp: "for carol"), from: Self.bob)
        let offer = try #require(await room.sent(CallSignal.offerKind))
        guard case .offer(let to, _, _) = offer.signal else { throw Unexpected() }
        #expect(to == Self.bob)
        #expect(await room.engine.accepted.isEmpty)
    }

    @Test func aLinkThatDoesNotConnectInTimeFails() async throws {
        let room = try await Room(joined: true, connectTimeout: .milliseconds(30))
        await room.receive(.join, from: Self.bob)
        #expect(await eventually { room.model.participants.map(\.link) == [.failed] })
        #expect(await eventually { await room.engine.closed.count == 1 })

        // Bob offering anew replaces the failed link.
        await room.receive(.offer(to: room.me, link: "00000000000000f1", sdp: "again"), from: Self.bob)
        #expect(await eventually { await room.engine.answered.count == 1 })
        let engineLink = try #require(await room.engine.answered.first?.link)
        await room.engine.emit(.connected, on: engineLink)
        #expect(await eventually { room.model.participants.map(\.link) == [.connected] })
        try await Task.sleep(for: .milliseconds(60))
        #expect(room.model.participants.map(\.link) == [.connected])
    }

    @Test func outsideTheRoomADeviceSeesWhoJoinsAndLeaves() async throws {
        let room = try await Room(joined: false)
        await room.receive(.join, from: Self.bob)
        #expect(await eventually { room.model.seen[Self.group]?.map(\.id) == [Self.bob] })
        #expect(room.model.seen[Self.group]?.first?.name == "Bob")
        #expect(room.model.seen[Self.group]?.first?.link == nil)
        #expect(await room.engine.offered.isEmpty)
        #expect(await room.service.sentEvents.isEmpty)

        await room.receive(.leave, from: Self.bob)
        #expect(await eventually { room.model.seen.isEmpty })
    }

    @Test func leavingSaysSoAndReleasesTheEngine() async throws {
        let room = try await Room(joined: true)
        await room.receive(.join, from: Self.bob)
        #expect(await eventually { await room.engine.offered.count == 1 })
        await room.engine.emit(.connected, on: try #require(await room.engine.offered.first))
        #expect(await eventually { room.model.participants.map(\.link) == [.connected] })

        await room.model.setMuted(true)
        #expect(room.model.isMuted)
        #expect(await room.engine.isMuted)

        await room.model.leave()
        #expect(room.model.joinedGroupID == nil)
        #expect(room.model.participants.isEmpty)
        #expect(room.model.isMuted == false)
        #expect(await room.engine.stopCount == 1)
        let leave = try #require(await room.sent(CallSignal.leaveKind))
        #expect(leave.session == room.me.sessionID)
        // Whoever was connected is still in the room after this device left it.
        #expect(room.model.seen[Self.group]?.map(\.id) == [Self.bob])

        // Joining again is a new session.
        await room.model.join(groupID: Self.group)
        let joins = await room.service.sentEvents.filter { $0.kind == CallSignal.joinKind }
        #expect(joins.count == 2)
        #expect(joins.first?.content != joins.last?.content)
    }

    @Test func withoutTheMicrophoneNobodyJoins() async throws {
        let room = try await Room(joined: false)
        await room.engine.set(startFailure: .microphoneDenied)
        await room.model.join(groupID: Self.group)
        #expect(room.model.joinedGroupID == nil)
        #expect(room.model.error == .microphoneDenied)
        #expect(await room.service.sentEvents.isEmpty)
    }

    @Test func aJoinThatCannotBeSentLeavesTheRoom() async throws {
        let room = try await Room(joined: false)
        await room.service.set(members: ["alice", "bob"], ofGroup: Self.group)
        await room.service.set(failure: .other("offline"))
        await room.model.join(groupID: Self.group)
        #expect(room.model.joinedGroupID == nil)
        #expect(room.model.error == .other("offline"))
    }

    @Test func aDeviceSharesItsScreenUntilItStopsOrLeaves() async throws {
        let room = try await Room(joined: true)
        #expect(room.model.canShareScreen)
        await room.model.startScreenShare()
        #expect(room.model.isSharingScreen)
        #expect(await room.engine.isSharingScreen)

        await room.model.stopScreenShare()
        #expect(room.model.isSharingScreen == false)
        #expect(await room.engine.shareStops == 1)
        await room.model.stopScreenShare()
        #expect(await room.engine.shareStops == 1)

        // Leaving ends the share with the call.
        await room.model.startScreenShare()
        #expect(room.model.isSharingScreen)
        await room.model.leave()
        #expect(room.model.isSharingScreen == false)
        #expect(await room.engine.isSharingScreen == false)
    }

    @Test func nothingIsSharedOutsideARoomOrFromADeviceThatCannot() async throws {
        let outside = try await Room(joined: false)
        await outside.model.startScreenShare()
        #expect(outside.model.isSharingScreen == false)
        #expect(await outside.engine.shareStarts == 0)

        let phone = try await Room(joined: true, canShareScreen: false)
        #expect(phone.model.canShareScreen == false)
        await phone.model.startScreenShare()
        #expect(phone.model.isSharingScreen == false)
        #expect(await phone.engine.shareStarts == 0)
    }

    @Test func pickingNothingSharesNothingAndARefusalIsShown() async throws {
        let room = try await Room(joined: true)
        await room.engine.set(picks: false)
        await room.model.startScreenShare()
        #expect(room.model.isSharingScreen == false)
        #expect(room.model.error == nil)

        await room.engine.set(shareFailure: .screenRecordingDenied)
        await room.model.startScreenShare()
        #expect(room.model.isSharingScreen == false)
        #expect(room.model.error == .screenRecordingDenied)
    }

    @Test func aShareThatEndsByItselfIsOver() async throws {
        let room = try await Room(joined: true)
        await room.model.startScreenShare()
        await room.engine.emit(.shareEnded)
        #expect(await eventually { room.model.isSharingScreen == false })
        #expect(await room.engine.shareStops == 0)

        await room.model.startScreenShare()
        #expect(room.model.isSharingScreen)
    }

    @Test func theFirstSharingDeviceInTheListIsShown() async throws {
        let room = try await Room(joined: true)
        await room.receive(.join, from: Self.bob)
        await room.receive(.join, from: Self.carol)
        let toBob = try #require(await room.engineLink(to: Self.bob))
        let toCarol = try #require(await room.engineLink(to: Self.carol))
        #expect(room.model.participants.map(\.isSharingScreen) == [false, false])
        #expect(room.model.shownScreen == nil)

        await room.engine.emit(.screen(link: toCarol, isOn: true))
        #expect(await eventually { room.model.shownScreen == Self.carol })
        #expect(room.model.participants.map(\.isSharingScreen) == [false, true])

        await room.engine.emit(.screen(link: toBob, isOn: true))
        #expect(await eventually { room.model.shownScreen == Self.bob })
        #expect(room.model.participants.map(\.isSharingScreen) == [true, true])

        await room.engine.emit(.screen(link: toBob, isOn: false))
        #expect(await eventually { room.model.shownScreen == Self.carol })

        // A screen of a link the room does not have changes nothing.
        await room.engine.emit(.screen(link: "no such link", isOn: true))
        await room.settle()
        #expect(room.model.participants.map(\.isSharingScreen) == [false, true])

        await room.receive(.leave, from: Self.carol)
        #expect(await eventually { room.model.shownScreen == nil })
        #expect(room.model.participants.map(\.id) == [Self.bob])
    }

    @Test func aLinkThatFailsShowsNoScreen() async throws {
        let room = try await Room(joined: true, connectTimeout: .milliseconds(30))
        await room.receive(.join, from: Self.bob)
        let toBob = try #require(await room.engineLink(to: Self.bob))
        await room.engine.emit(.screen(link: toBob, isOn: true))
        #expect(await eventually { room.model.shownScreen == Self.bob })
        #expect(await eventually { room.model.participants.map(\.link) == [.failed] })
        #expect(room.model.shownScreen == nil)
        #expect(room.model.participants.map(\.isSharingScreen) == [false])
    }

    @Test func aViewGetsThePicturesOfADevicesScreen() async throws {
        let room = try await Room(joined: true)
        await room.receive(.join, from: Self.bob)
        let toBob = try #require(await room.engineLink(to: Self.bob))

        var pictures = await room.model.screenFrames(of: Self.bob).makeAsyncIterator()
        await room.engine.emit(.generated(step: 0, width: 32, height: 16), on: toBob)
        let picture = await pictures.next()
        #expect(picture?.width == 32)
        #expect(picture?.height == 16)

        // A device this one has no link to has no pictures.
        var none = await room.model.screenFrames(of: Self.carol).makeAsyncIterator()
        #expect(await none.next() == nil)
    }

    @Test func signalsSurviveTheirWireFormat() throws {
        let signals: [CallSignal] = [
            .join, .leave, .offer(to: Self.bob, link: "00000000000000f1", sdp: "v=0\r\na=x\r\n"),
            .answer(to: Self.carol, link: "00000000000000f2", sdp: "v=0\r\n"),
        ]
        for signal in signals {
            let parsed = try #require(
                CallSignal.parse(kind: signal.kind, content: signal.content(session: "00000000000000a0")))
            #expect(parsed.session == "00000000000000a0")
            #expect(parsed.signal == signal)
        }
        #expect(
            CallSignal.join.content(session: "00000000000000a0") == #"{"session":"00000000000000a0","v":1}"#)
        #expect(CallSignal.isID(CallSignal.randomID()))

        let join = CallSignal.joinKind
        #expect(CallSignal.parse(kind: 9, content: #"{"session":"00000000000000a0","v":1}"#) == nil)
        #expect(CallSignal.parse(kind: join, content: #"{"session":"00000000000000a0","v":2}"#) == nil)
        #expect(CallSignal.parse(kind: join, content: #"{"session":"00000000000000A0","v":1}"#) == nil)
        #expect(CallSignal.parse(kind: join, content: #"{"session":"a0","v":1}"#) == nil)
        #expect(CallSignal.parse(kind: join, content: "not json") == nil)
        #expect(
            CallSignal.parse(kind: CallSignal.offerKind, content: #"{"session":"00000000000000a0","v":1}"#) == nil)
        #expect(CallPeer(accountID: "a", sessionID: "f") < CallPeer(accountID: "b", sessionID: "0"))
        #expect(CallPeer(accountID: "a", sessionID: "0") < CallPeer(accountID: "a", sessionID: "f"))
    }
}

private struct Unexpected: Error {}

/// One account's voice room model with its fakes. Events are delivered as the account's own
/// MarmotKit would deliver them.
@MainActor
private struct Room {
    let service = FakeChatService()
    let engine: FakeCallEngine
    let model: VoiceRoomModel
    let me: CallPeer
    let now = Date(timeIntervalSince1970: 1_800_000_000)
    private let observing: Task<Void, Never>

    init(
        account: String = "alice", joined: Bool, connectTimeout: Duration = .seconds(30), canShareScreen: Bool = true
    ) async throws {
        engine = FakeCallEngine(canShareScreen: canShareScreen)
        let now = self.now
        let ids = IDs(first: account == "alice" ? 0xa0 : 0xc5)
        me = CallPeer(accountID: account, sessionID: String(format: "%016x", account == "alice" ? 0xa0 : 0xc5))
        await service.set(members: ["alice", "bob", "carol"], ofGroup: VoiceRoomTests.group)
        model = VoiceRoomModel(
            account: .test(account), service: service, engine: engine,
            timing: VoiceRoomModel.Timing(maxEventAge: 60, connectTimeout: connectTimeout), now: { now },
            makeID: { ids.next() })
        let model = self.model
        observing = Task { await model.observe() }
        let service = self.service
        let engine = self.engine
        guard await eventually({
            let events = await service.openEventFeeds
            let links = await engine.openFeeds
            let screens = await engine.openScreenFeeds
            return events == 1 && links == 1 && screens == 1
        }) else { throw Unexpected() }
        if joined {
            await model.join(groupID: VoiceRoomTests.group)
            guard model.joinedGroupID == VoiceRoomTests.group else { throw Unexpected() }
        }
    }

    func receive(_ signal: CallSignal, from peer: CallPeer, sentAt: Date? = nil) async {
        let message = GroupMessage(
            id: UUID().uuidString, senderID: peer.accountID, kind: signal.kind,
            content: signal.content(session: peer.sessionID), tags: [], sentAt: sentAt ?? now)
        await service.push(
            event: GroupEvent(accountID: me.accountID, groupID: VoiceRoomTests.group, payload: .message(message)))
    }

    /// The first event of a kind this device sent, once it has sent one.
    func sent(_ kind: UInt64) async -> (session: String, signal: CallSignal)? {
        let service = self.service
        guard await eventually({ await service.sentEvents.contains { $0.kind == kind } }),
            let event = await service.sentEvents.first(where: { $0.kind == kind })
        else { return nil }
        return CallSignal.parse(kind: event.kind, content: event.content)
    }

    /// The engine's name for the link this device offered to another, once it has.
    func engineLink(to peer: CallPeer) async -> String? {
        let service = self.service
        let prefix = "offer:"
        let find: @Sendable () async -> String? = {
            for event in await service.sentEvents {
                if case .offer(let to, _, let sdp)? = CallSignal.parse(kind: event.kind, content: event.content)?.signal,
                    to == peer, sdp.hasPrefix(prefix)
                {
                    return String(sdp.dropFirst(prefix.count))
                }
            }
            return nil
        }
        guard await eventually({ await find() != nil }) else { return nil }
        return await find()
    }

    /// Lets everything already delivered be handled, before a test claims nothing happened.
    func settle() async {
        try? await Task.sleep(for: .milliseconds(40))
    }
}

/// Sessions and links in a known order: the first is the device's session.
private final class IDs: @unchecked Sendable {
    private let lock = NSLock()
    private var value: UInt64

    init(first: UInt64) { value = first }

    func next() -> String {
        lock.withLock {
            defer { value += 1 }
            return String(format: "%016llx", value)
        }
    }
}
