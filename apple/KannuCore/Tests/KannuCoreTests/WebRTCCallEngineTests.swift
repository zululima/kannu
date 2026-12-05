import Foundation
import Testing

@testable import KannuCore

#if os(macOS)
import CoreAudio
#endif

/// Real WebRTC, every engine in this one process. The engines run without an audio device and
/// offer only loopback addresses, so the tests open no microphone and send nothing to a
/// network.
@Suite(.serialized) struct WebRTCCallEngineTests {
    static let options = WebRTCCallEngine.Options(
        stunServers: [], audio: .silent, loopbackOnly: true, gatheringTimeout: .seconds(5))

    @Test(.timeLimit(.minutes(1)))
    func twoEnginesConnectAndCarryAudio() async throws {
        let microphoneWasIdle = Microphone.isIdle
        let alice = WebRTCCallEngine(options: Self.options)
        let bob = WebRTCCallEngine(options: Self.options)
        let aliceStates = States(await alice.updates())
        let bobStates = States(await bob.updates())
        try await alice.start()
        try await bob.start()

        let offer = try await alice.offer(link: "to-bob")
        #expect(offer.contains("m=audio"))
        #expect(offer.contains("a=fingerprint:sha-256 "))
        let candidates = offer.components(separatedBy: "\r\n").filter { $0.hasPrefix("a=candidate:") }
        #expect(!candidates.isEmpty)
        #expect(candidates.allSatisfy { $0.contains(" 127.0.0.1 ") || $0.contains(" ::1 ") })

        let answer = try await bob.answer(link: "to-alice", offer: offer)
        #expect(answer.contains("a=fingerprint:sha-256 "))
        try await alice.accept(answer: answer, link: "to-bob")
        print("[webrtc test] offer \(offer.utf8.count) bytes with \(candidates.count) candidates, answer \(answer.utf8.count) bytes")

        #expect(await until { await aliceStates.last("to-bob") == .connected })
        #expect(await until { await bobStates.last("to-alice") == .connected })

        // Encrypted audio packets arriving at both ends: the link carries media.
        #expect(await until { await (alice.audioCounters(link: "to-bob")?.packetsReceived ?? 0) > 20 })
        #expect(await until { await (bob.audioCounters(link: "to-alice")?.packetsReceived ?? 0) > 20 })
        let counted = (await alice.audioCounters(link: "to-bob"), await bob.audioCounters(link: "to-alice"))
        print("[webrtc test] audio packets: \(String(describing: counted))")
        if microphoneWasIdle == true { #expect(Microphone.isIdle == true) }
        print("[webrtc test] microphone idle before: \(String(describing: microphoneWasIdle)), during: \(String(describing: Microphone.isIdle))")

        await alice.stop()
        await bob.stop()
    }

    /// What the design rests on: a device only links to the holder of the certificate whose
    /// fingerprint came in the description it was given. Alice gets a forged answer, then Bob a
    /// forged offer.
    @Test(.timeLimit(.minutes(2)), arguments: [true, false])
    func aLinkNeverConnectsToACertificateItsDescriptionDoesNotName(forgedAnswer: Bool) async throws {
        let alice = WebRTCCallEngine(options: Self.options)
        let bob = WebRTCCallEngine(options: Self.options)
        let aliceStates = States(await alice.updates())
        let bobStates = States(await bob.updates())
        try await alice.start()
        try await bob.start()

        let offer = try await alice.offer(link: "to-bob")
        let answer = try await bob.answer(
            link: "to-alice", offer: forgedAnswer ? offer : try Self.withAnotherFingerprint(offer))
        try await alice.accept(answer: forgedAnswer ? try Self.withAnotherFingerprint(answer) : answer, link: "to-bob")

        let deceived = forgedAnswer ? (alice, aliceStates, "to-bob") : (bob, bobStates, "to-alice")
        let other = forgedAnswer ? (bob, bobStates, "to-alice") : (alice, aliceStates, "to-bob")
        #expect(await until(seconds: 40) { await deceived.1.last(deceived.2) == .failed })
        #expect(await deceived.1.all(deceived.2).contains(.connected) == false)
        #expect(await deceived.0.audioCounters(link: deceived.2)?.packetsReceived == 0)
        // The other device checked a true description, so it may get as far as connected
        // before the refusal reaches it. It does not stay there and hears nothing.
        #expect(await until(seconds: 40) { await other.1.last(other.2) != .connected })
        #expect(await other.0.audioCounters(link: other.2)?.packetsReceived == 0)
        print("[webrtc test] forged \(forgedAnswer ? "answer" : "offer"): deceived device \(await deceived.1.all(deceived.2)), other device \(await other.1.all(other.2))")

        await alice.stop()
        await bob.stop()
    }

    /// Three accounts, each with the room's model over a real engine, the group a table in
    /// memory. All join at the same moment, so offers cross, and every device still ends up
    /// linked to both others.
    @MainActor
    @Test(.timeLimit(.minutes(2)))
    func threeDevicesFormAMesh() async throws {
        let hub = FakeGroupHub()
        let names = ["alice", "bob", "carol"]
        var made: [VoiceRoomModel] = []
        var observing: [Task<Void, Never>] = []
        for name in names {
            let service = FakeChatService()
            await service.set(members: names, ofGroup: "group")
            await service.set(hub: hub)
            await hub.add(service, for: name)
            let engine = WebRTCCallEngine(options: Self.options)
            let model = VoiceRoomModel(account: .test(name), service: service, engine: engine)
            observing.append(Task { await model.observe() })
            #expect(await eventually { await service.openEventFeeds == 1 })
            made.append(model)
        }
        let rooms = made

        await withTaskGroup(of: Void.self) { group in
            for room in rooms { group.addTask { await room.join(groupID: "group") } }
        }
        #expect(rooms.allSatisfy { $0.joinedGroupID == "group" })
        for room in rooms {
            #expect(await until { await room.participants.map(\.link) == [.connected, .connected] })
            #expect(Set(room.participants.map(\.id.accountID)) == Set(names).subtracting([room.account.id]))
        }

        await rooms[2].leave()
        #expect(await until {
            let left = await (rooms[0].participants.count, rooms[1].participants.count)
            return left == (1, 1)
        })
        #expect(rooms[0].participants.map(\.link) == [.connected])

        for room in rooms { await room.leave() }
        observing.forEach { $0.cancel() }
    }

    /// Flips one hex digit of the certificate fingerprint in a description.
    static func withAnotherFingerprint(_ sdp: String) throws -> String {
        let marker = "a=fingerprint:sha-256 "
        let start = try #require(sdp.range(of: marker)).upperBound
        var forged = sdp
        forged.replaceSubrange(start...start, with: sdp[start] == "0" ? "1" : "0")
        return forged
    }
}

private actor States {
    private var seen: [CallLinkUpdate] = []

    init(_ stream: AsyncStream<CallLinkUpdate>) {
        Task { await self.read(stream) }
    }

    private func read(_ stream: AsyncStream<CallLinkUpdate>) {
        Task {
            for await update in stream { self.append(update) }
        }
    }

    private func append(_ update: CallLinkUpdate) { seen.append(update) }

    func last(_ link: String) -> CallLinkState? { seen.last { $0.link == link }?.state }
    func all(_ link: String) -> [CallLinkState] { seen.filter { $0.link == link }.map(\.state) }
}

private func until(seconds: Int = 20, _ condition: @Sendable () async -> Bool) async -> Bool {
    let deadline = ContinuousClock.now.advanced(by: .seconds(seconds))
    while ContinuousClock.now < deadline {
        if await condition() { return true }
        try? await Task.sleep(for: .milliseconds(50))
    }
    return await condition()
}

private enum Microphone {
    /// Whether no process on this Mac has the default input device running. Nil where that
    /// cannot be asked.
    static var isIdle: Bool? {
        #if os(macOS)
        var device = AudioDeviceID(0)
        var size = UInt32(MemoryLayout<AudioDeviceID>.size)
        var address = AudioObjectPropertyAddress(
            mSelector: kAudioHardwarePropertyDefaultInputDevice, mScope: kAudioObjectPropertyScopeGlobal,
            mElement: kAudioObjectPropertyElementMain)
        guard
            AudioObjectGetPropertyData(AudioObjectID(kAudioObjectSystemObject), &address, 0, nil, &size, &device)
                == noErr, device != kAudioObjectUnknown
        else { return nil }
        var running = UInt32(0)
        size = UInt32(MemoryLayout<UInt32>.size)
        address.mSelector = kAudioDevicePropertyDeviceIsRunningSomewhere
        guard AudioObjectGetPropertyData(device, &address, 0, nil, &size, &running) == noErr else { return nil }
        return running == 0
        #else
        return nil
        #endif
    }
}
