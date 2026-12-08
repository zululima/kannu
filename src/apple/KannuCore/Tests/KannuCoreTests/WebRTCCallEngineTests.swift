import CoreVideo
import Foundation
import Testing

@testable import KannuCore

#if os(macOS)
import CoreAudio
#endif

/// Real WebRTC, every engine in this one process. The engines run without an audio device and
/// offer only loopback addresses, so the tests open no microphone and send nothing to a
/// network. A screen they share is a generated one.
@Suite(.serialized) struct WebRTCCallEngineTests {
    static let options = options(screen: nil)

    /// A still screen is sent again ten times as often as in the app and counts as off three
    /// times as soon, so the tests need not wait for either.
    static func options(screen: (any ScreenSource)?) -> WebRTCCallEngine.Options {
        WebRTCCallEngine.Options(
            stunServers: [], audio: .silent, loopbackOnly: true, gatheringTimeout: .seconds(5), screen: screen,
            screenRefresh: .milliseconds(100), screenTimeout: .seconds(1))
    }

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

    /// The rules of src/docs/design.md for a share: the video section is in every description
    /// from the start, and a share begins and ends on it with no new offer or answer.
    @Test(.timeLimit(.minutes(1)))
    func aShareReachesTheOtherDeviceWithoutANewOfferAndStops() async throws {
        let screen = GeneratedScreenSource(.moving)
        let alice = WebRTCCallEngine(options: Self.options(screen: screen))
        let bob = WebRTCCallEngine(options: Self.options)
        #expect(alice.canShareScreen)
        #expect(!bob.canShareScreen)
        let aliceScreens = Screens(await alice.screenUpdates())
        let bobScreens = Screens(await bob.screenUpdates())
        try await alice.start()
        try await bob.start()

        let (offer, answer) = try await Self.link(alice, "to-bob", bob, "to-alice")
        for description in [offer, answer] {
            #expect(description.utf8.count <= CallSignal.maxDescriptionBytes)
            let video = try #require(description.components(separatedBy: "m=video").dropFirst().first)
            #expect(video.contains("a=sendrecv"))
            let codecs = video.components(separatedBy: "\r\n").filter { $0.hasPrefix("a=rtpmap:") }
                .compactMap { $0.split(separator: " ").last?.split(separator: "/").first.map(String.init) }
            #expect(codecs.first == "H264")
            #expect(codecs.contains("VP8"))
            #expect(Set(codecs).isSubset(of: ["H264", "VP8", "rtx", "red", "ulpfec"]))
            print("[webrtc test] video codecs: \(codecs)")
        }
        print("[webrtc test] with a video section: offer \(offer.utf8.count) bytes, answer \(answer.utf8.count) bytes")
        #expect(await until { await (bob.audioCounters(link: "to-alice")?.packetsReceived ?? 0) > 20 })
        #expect(await bobScreens.all.isEmpty)
        #expect(try await bob.startScreenShare() == false)

        #expect(try await alice.startScreenShare())
        #expect(await until { await bobScreens.all == [.screen(link: "to-alice", isOn: true)] })
        let picture = try #require(await Self.first(of: await bob.screenFrames(link: "to-alice")))
        #expect(picture.width == GeneratedScreenSource.width)
        #expect(picture.height == GeneratedScreenSource.height)
        print("[webrtc test] received a picture of \(picture.width) x \(picture.height), pixel format \(Self.fourCharacters(CVPixelBufferGetPixelFormatType(picture.pixelBuffer)))")

        await alice.stopScreenShare()
        #expect(await until { await bobScreens.all.last == .screen(link: "to-alice", isOn: false) })
        #expect(await screen.stopCount == 1)
        #expect(await aliceScreens.all.isEmpty)

        // The same link carries a second share.
        #expect(try await alice.startScreenShare())
        #expect(await until { await bobScreens.all.last == .screen(link: "to-alice", isOn: true) })
        let pictures = await bob.screenFrames(link: "to-alice")
        await bob.close(link: "to-alice")
        #expect(await until { await bobScreens.all.last == .screen(link: "to-alice", isOn: false) })
        var left = 0
        for await _ in pictures { left += 1 }
        #expect(left <= 1)

        await alice.stop()
        await bob.stop()
        #expect(await screen.stopCount == 2)
    }

    @Test(.timeLimit(.minutes(1)))
    func aLinkOpenedOrAnsweredWhileSharingCarriesTheScreen() async throws {
        let alice = WebRTCCallEngine(options: Self.options(screen: GeneratedScreenSource(.moving)))
        let bob = WebRTCCallEngine(options: Self.options)
        let carol = WebRTCCallEngine(options: Self.options)
        let bobScreens = Screens(await bob.screenUpdates())
        let carolScreens = Screens(await carol.screenUpdates())
        for engine in [alice, bob, carol] { try await engine.start() }
        #expect(try await alice.startScreenShare())

        try await Self.link(alice, "to-bob", bob, "to-alice")
        #expect(await until { await bobScreens.all == [.screen(link: "to-alice", isOn: true)] })
        try await Self.link(carol, "to-alice", alice, "to-carol")
        #expect(await until { await carolScreens.all == [.screen(link: "to-alice", isOn: true)] })
        let picture = try #require(await Self.first(of: await carol.screenFrames(link: "to-alice")))
        #expect(picture.width == GeneratedScreenSource.width)

        for engine in [alice, bob, carol] { await engine.stop() }
    }

    /// At the app's own timings and a full screen's size, where a still screen's pictures
    /// were once dropped by the encoder for longer than a screen may go without one.
    @Test(.timeLimit(.minutes(1)))
    func aScreenThatStandsStillStaysOn() async throws {
        var sharing = Self.options(screen: GeneratedScreenSource(.still, width: 1920, height: 1080))
        sharing.screenRefresh = .seconds(1)
        var watching = Self.options
        watching.screenTimeout = .seconds(3)
        let alice = WebRTCCallEngine(options: sharing)
        let bob = WebRTCCallEngine(options: watching)
        let bobScreens = Screens(await bob.screenUpdates())
        try await alice.start()
        try await bob.start()
        try await Self.link(alice, "to-bob", bob, "to-alice")
        #expect(try await alice.startScreenShare())
        #expect(await until { await bobScreens.all == [.screen(link: "to-alice", isOn: true)] })

        let start = ContinuousClock.now
        let drawing = Task {
            var times: [Duration] = []
            var size = (0, 0)
            for await picture in await bob.screenFrames(link: "to-alice") {
                times.append(ContinuousClock.now - start)
                size = (picture.width, picture.height)
            }
            return (times, size)
        }
        try await Task.sleep(for: .seconds(9))
        #expect(await bobScreens.all == [.screen(link: "to-alice", isOn: true)])
        await alice.stop()
        await bob.stop()
        let (times, size) = await drawing.value
        #expect(size == (1920, 1080))
        let gaps = zip(times.dropFirst(), times).map { $0 - $1 }
        #expect((gaps.max() ?? .seconds(9)) < .seconds(2.5))
        #expect((times.last ?? .zero) > .seconds(7.5))
        print("[webrtc test] one picture from the source, \(times.count) drawn at the other device in 9 seconds, longest wait \(gaps.max() ?? .zero)")
    }

    @Test(.timeLimit(.minutes(1)))
    func aShareEndsWhenItsSourceDoes() async throws {
        let screen = GeneratedScreenSource(.ending(after: 10))
        let alice = WebRTCCallEngine(options: Self.options(screen: screen))
        let bob = WebRTCCallEngine(options: Self.options)
        let aliceScreens = Screens(await alice.screenUpdates())
        let bobScreens = Screens(await bob.screenUpdates())
        try await alice.start()
        try await bob.start()
        try await Self.link(alice, "to-bob", bob, "to-alice")

        #expect(try await alice.startScreenShare())
        #expect(await until { await aliceScreens.all == [.shareEnded] })
        #expect(await screen.stopCount == 1)
        #expect(await until {
            await bobScreens.all == [.screen(link: "to-alice", isOn: true), .screen(link: "to-alice", isOn: false)]
        })

        #expect(try await alice.startScreenShare())
        #expect(await until { await aliceScreens.all == [.shareEnded, .shareEnded] })
        await alice.stop()
        await bob.stop()
    }

    @Test(.timeLimit(.minutes(1)))
    func nothingPickedSharesNothing() async throws {
        let screen = GeneratedScreenSource(.nothingPicked)
        let alice = WebRTCCallEngine(options: Self.options(screen: screen))
        #expect(try await alice.startScreenShare() == false)
        #expect(await screen.startCount == 0)
        try await alice.start()
        #expect(try await alice.startScreenShare() == false)
        #expect(await screen.startCount == 1)
        await alice.stop()
        #expect(await screen.stopCount == 0)
    }

    @Test(.timeLimit(.minutes(1)))
    func anOfferWithoutAVideoSectionLeavesTheLinkWithoutAScreen() async throws {
        let alice = WebRTCCallEngine(options: Self.options)
        let bob = WebRTCCallEngine(options: Self.options(screen: GeneratedScreenSource(.moving)))
        try await alice.start()
        try await bob.start()
        #expect(try await bob.startScreenShare())

        let offer = try await alice.offer(link: "to-bob")
        let audioOnly = try #require(offer.components(separatedBy: "m=video").first)
            .replacingOccurrences(of: "a=group:BUNDLE 0 1", with: "a=group:BUNDLE 0")
        #expect(audioOnly != offer)
        let answer = try await bob.answer(link: "to-alice", offer: audioOnly)
        #expect(answer.contains("m=audio"))
        #expect(!answer.contains("m=video"))
        var pictures = 0
        for await _ in await bob.screenFrames(link: "to-alice") { pictures += 1 }
        #expect(pictures == 0)

        await alice.stop()
        await bob.stop()
    }

    @Test func aSoftwareDecodersPictureBecomesAPixelBufferOfTwoPlanes() throws {
        let luma = (0..<24).map { UInt8(16 + $0) }
        let frame = try #require(
            WebRTCCallEngine.screenFrame(width: 6, height: 4, y: luma, u: [60, 61, 62, 63, 64, 65], v: [200, 201, 202, 203, 204, 205]))
        #expect(frame.width == 6)
        #expect(frame.height == 4)
        let buffer = frame.pixelBuffer
        #expect(CVPixelBufferGetPixelFormatType(buffer) == kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange)
        #expect(CVPixelBufferGetIOSurface(buffer) != nil)
        CVPixelBufferLockBaseAddress(buffer, .readOnly)
        defer { CVPixelBufferUnlockBaseAddress(buffer, .readOnly) }
        func rows(ofPlane plane: Int, width: Int, height: Int) throws -> [UInt8] {
            let base = try #require(CVPixelBufferGetBaseAddressOfPlane(buffer, plane)).assumingMemoryBound(to: UInt8.self)
            let stride = CVPixelBufferGetBytesPerRowOfPlane(buffer, plane)
            return (0..<height).flatMap { row in (0..<width).map { base[row * stride + $0] } }
        }
        #expect(try rows(ofPlane: 0, width: 6, height: 4) == luma)
        #expect(try rows(ofPlane: 1, width: 6, height: 2) == [60, 200, 61, 201, 62, 202, 63, 203, 64, 204, 65, 205])

        #expect(WebRTCCallEngine.screenFrame(width: 6, height: 4, y: luma, u: [60], v: [200]) == nil)
        let odd = try #require(
            WebRTCCallEngine.screenFrame(
                width: 5, height: 3, y: Array(luma.prefix(15)), u: [60, 61, 62, 63, 64, 65], v: [200, 201, 202, 203, 204, 205]))
        #expect((odd.width, odd.height) == (5, 3))
    }

    @Test func aCaptureIsAtMost1920PixelsOnItsLongerSide() {
        #expect(ScreenCapture.size(of: CGSize(width: 1512, height: 982), scale: 2) == (1920, 1246))
        #expect(ScreenCapture.size(of: CGSize(width: 1920, height: 1080), scale: 1) == (1920, 1080))
        #expect(ScreenCapture.size(of: CGSize(width: 800, height: 600), scale: 1) == (800, 600))
        #expect(ScreenCapture.size(of: CGSize(width: 500, height: 1200), scale: 2) == (800, 1920))
        #expect(ScreenCapture.size(of: CGSize(width: 301, height: 201), scale: 1) == (300, 200))
        #expect(ScreenCapture.size(of: .zero, scale: 2) == (2, 2))
    }

    /// Links two started engines and waits until both say so.
    @discardableResult
    static func link(
        _ offering: WebRTCCallEngine, _ offeringLink: String, _ answering: WebRTCCallEngine, _ answeringLink: String
    ) async throws -> (offer: String, answer: String) {
        let offer = try await offering.offer(link: offeringLink)
        let answer = try await answering.answer(link: answeringLink, offer: offer)
        try await offering.accept(answer: answer, link: offeringLink)
        #expect(await until { await (offering.audioCounters(link: offeringLink)?.packetsReceived ?? 0) > 0 })
        #expect(await until { await (answering.audioCounters(link: answeringLink)?.packetsReceived ?? 0) > 0 })
        return (offer, answer)
    }

    /// The first picture of a stream, nil if none comes in ten seconds.
    static func first(of pictures: AsyncStream<ScreenFrame>) async -> ScreenFrame? {
        await withTaskGroup(of: ScreenFrame?.self) { group in
            group.addTask {
                for await picture in pictures { return picture }
                return nil
            }
            group.addTask {
                try? await Task.sleep(for: .seconds(10))
                return nil
            }
            defer { group.cancelAll() }
            return await group.next() ?? nil
        }
    }

    static func fourCharacters(_ code: OSType) -> String {
        String(bytes: [24, 16, 8, 0].map { UInt8(code >> $0 & 0xff) }, encoding: .ascii) ?? "\(code)"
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

private actor Screens {
    private(set) var all: [CallScreenUpdate] = []

    init(_ stream: AsyncStream<CallScreenUpdate>) {
        Task { await self.read(stream) }
    }

    private func read(_ stream: AsyncStream<CallScreenUpdate>) {
        Task {
            for await update in stream { self.append(update) }
        }
    }

    private func append(_ update: CallScreenUpdate) { all.append(update) }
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
