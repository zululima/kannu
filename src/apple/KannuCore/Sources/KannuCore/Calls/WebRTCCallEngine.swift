import AVFoundation
import Foundation
@preconcurrency import LiveKitWebRTC

/// The call engine on WebRTC. The only file that imports the WebRTC build, so another build
/// replaces this file and nothing else.
public actor WebRTCCallEngine: CallEngine {
    public struct Options: Sendable {
        public enum Audio: Sendable {
            case microphone
            /// No audio device at all: the engine sends silence and plays nothing. For tests,
            /// which must never open the microphone.
            case silent
        }

        public var stunServers: [String]
        public var audio: Audio
        /// Offers only this machine's loopback addresses, so a test stays off the network.
        public var loopbackOnly: Bool
        /// How long an offer or an answer waits for the device's candidates before it goes
        /// out with the ones found so far.
        public var gatheringTimeout: Duration
        /// What this device shares. Nil where it shares nothing: the iPhone.
        public var screen: (any ScreenSource)?
        /// A share whose source delivered nothing for this long sends its last picture again.
        public var screenRefresh: Duration
        /// A link's screen is off once no picture arrived on it for this long.
        public var screenTimeout: Duration

        public init(
            stunServers: [String] = KannuConfiguration.defaultStunServers, audio: Audio = .microphone,
            loopbackOnly: Bool = false, gatheringTimeout: Duration = .seconds(2),
            screen: (any ScreenSource)? = Options.systemScreen, screenRefresh: Duration = .seconds(1),
            screenTimeout: Duration = .seconds(3)
        ) {
            self.stunServers = stunServers
            self.audio = audio
            self.loopbackOnly = loopbackOnly
            self.gatheringTimeout = gatheringTimeout
            self.screen = screen
            self.screenRefresh = screenRefresh
            self.screenTimeout = screenTimeout
        }

        /// The Mac's screen through the system's picker. The iPhone shares nothing.
        public static var systemScreen: (any ScreenSource)? {
            #if os(macOS)
            SystemScreenSource()
            #else
            nil
            #endif
        }
    }

    /// Audio packets a link has sent and received, as WebRTC's statistics count them.
    struct AudioCounters: Sendable, Equatable {
        var packetsSent: Int
        var packetsReceived: Int
    }

    private let options: Options
    private var factory: LKRTCPeerConnectionFactory?
    private var audioTrack: LKRTCAudioTrack?
    private var links: [String: Link] = [:]
    private var share: Share?
    private var isPicking = false
    private var feed: AsyncStream<CallLinkUpdate>.Continuation?
    private var screenFeed: AsyncStream<CallScreenUpdate>.Continuation?
    /// WebRTC reports a link's states and pictures from its own threads. They pass through
    /// one stream so they reach the readers in the order they happened.
    private let reports: AsyncStream<Report>
    private let reporter: AsyncStream<Report>.Continuation
    private var forwarding: Task<Void, Never>?

    public init(options: Options = Options()) {
        self.options = options
        (reports, reporter) = AsyncStream.makeStream(of: Report.self)
    }

    deinit {
        reporter.finish()
    }

    public func start() async throws {
        guard factory == nil else { return }
        if options.audio == .microphone {
            guard await Self.microphoneAllowed() else { throw KannuError.microphoneDenied }
            try Self.setAudioSession(active: true)
        }
        _ = Self.ssl
        if forwarding == nil {
            let reports = self.reports
            forwarding = Task { [weak self] in
                for await report in reports { await self?.forward(report) }
            }
        }
        let factory = LKRTCPeerConnectionFactory(
            audioDeviceModuleType: .audioEngine, bypassVoiceProcessing: false,
            encoderFactory: LKRTCDefaultVideoEncoderFactory(), decoderFactory: LKRTCDefaultVideoDecoderFactory(),
            audioProcessingModule: nil)
        if options.audio == .silent {
            // Must hold before the first track exists: a track makes the module start its
            // engine, and outside this mode the engine opens the microphone.
            guard factory.audioDeviceModule.setManualRenderingMode(true) == 0,
                factory.audioDeviceModule.isManualRenderingMode
            else { throw KannuError.other("WebRTC refused to run without an audio device") }
        }
        if options.loopbackOnly {
            let networks = LKRTCPeerConnectionFactoryOptions()
            networks.disableNetworkMonitor = true
            networks.ignoreLoopbackNetworkAdapter = false
            networks.ignoreWiFiNetworkAdapter = true
            networks.ignoreEthernetNetworkAdapter = true
            networks.ignoreCellularNetworkAdapter = true
            networks.ignoreVPNNetworkAdapter = true
            factory.setOptions(networks)
        }
        audioTrack = factory.audioTrack(with: factory.audioSource(with: nil), trackId: "audio")
        self.factory = factory
    }

    public func stop() async {
        let wasSharing = endShare()
        for id in Array(links.keys) { drop(id) }
        audioTrack = nil
        if factory != nil {
            factory = nil
            if options.audio == .microphone { try? Self.setAudioSession(active: false) }
        }
        if wasSharing { await options.screen?.stop() }
    }

    public func setMuted(_ muted: Bool) async {
        audioTrack?.isEnabled = !muted
    }

    public func offer(link id: String) async throws -> String {
        let link = try open(id, offering: true)
        let offer = try await link.connection.offer()
        try await link.connection.setLocal(LKRTCSessionDescription(type: .offer, sdp: offer))
        return try await description(of: link)
    }

    public func answer(link id: String, offer: String) async throws -> String {
        let link = try open(id, offering: false)
        try await link.connection.setRemote(LKRTCSessionDescription(type: .offer, sdp: offer))
        adoptScreen(of: link, named: id)
        let answer = try await link.connection.answer()
        try await link.connection.setLocal(LKRTCSessionDescription(type: .answer, sdp: answer))
        return try await description(of: link)
    }

    public func accept(answer: String, link id: String) async throws {
        guard let link = links[id] else { throw KannuError.other("no such link") }
        try await link.connection.setRemote(LKRTCSessionDescription(type: .answer, sdp: answer))
    }

    public func close(link id: String) async {
        drop(id)
    }

    public func updates() async -> AsyncStream<CallLinkUpdate> {
        feed?.finish()
        let (stream, continuation) = AsyncStream.makeStream(of: CallLinkUpdate.self)
        feed = continuation
        return stream
    }

    public nonisolated var canShareScreen: Bool { options.screen != nil }

    public func startScreenShare() async throws -> Bool {
        guard let factory, let screen = options.screen else { return false }
        guard share == nil, !isPicking else { return share != nil }
        isPicking = true
        defer { isPicking = false }
        guard let pictures = try await screen.start() else { return false }
        // The call may have ended while the person picked.
        guard self.factory === factory else {
            await screen.stop()
            return false
        }
        let source = factory.videoSource(forScreenCast: true)
        let track = factory.videoTrack(with: source, trackId: "screen")
        let feed = ScreenFeed(source: source)
        let id = UUID()
        let refresh = options.screenRefresh
        for link in links.values { link.screen?.sender.track = track }
        let pump = Task { [weak self] in
            await withTaskGroup(of: Void.self) { group in
                group.addTask {
                    for await picture in pictures { feed.send(picture) }
                }
                group.addTask {
                    while !Task.isCancelled { try? await Task.sleep(for: feed.refresh(every: refresh)) }
                }
                await group.next()
                group.cancelAll()
            }
            await self?.sourceEnded(id)
        }
        share = Share(id: id, track: track, pump: pump)
        return true
    }

    public func stopScreenShare() async {
        if endShare() { await options.screen?.stop() }
    }

    public func screenUpdates() async -> AsyncStream<CallScreenUpdate> {
        screenFeed?.finish()
        let (stream, continuation) = AsyncStream.makeStream(of: CallScreenUpdate.self)
        screenFeed = continuation
        return stream
    }

    public func screenFrames(link id: String) async -> AsyncStream<ScreenFrame> {
        guard let renderer = links[id]?.screen?.renderer else { return AsyncStream { $0.finish() } }
        return renderer.pictures()
    }

    func audioCounters(link id: String) async -> AudioCounters? {
        guard let link = links[id] else { return nil }
        return await link.connection.audioCounters()
    }

    var openLinks: [String] { Array(links.keys) }

    // MARK: Links

    private func open(_ id: String, offering: Bool) throws -> Link {
        guard let factory, let audioTrack else { throw KannuError.other("the call engine is not started") }
        drop(id)

        let configuration = LKRTCConfiguration()
        configuration.sdpSemantics = .unifiedPlan
        configuration.bundlePolicy = .maxBundle
        configuration.rtcpMuxPolicy = .require
        configuration.tcpCandidatePolicy = .disabled
        configuration.continualGatheringPolicy = .gatherOnce
        if !options.stunServers.isEmpty {
            configuration.iceServers = [LKRTCIceServer(urlStrings: options.stunServers)]
        }
        let observer = LinkObserver(link: id, reporter: reporter)
        guard
            let connection = factory.peerConnection(
                with: configuration, constraints: LKRTCMediaConstraints(mandatoryConstraints: nil, optionalConstraints: nil),
                delegate: observer)
        else { throw KannuError.other("WebRTC could not open a link") }
        // One transceiver that sends this device's audio and receives the other's. On an
        // answering link the offer's audio section takes it over.
        connection.add(audioTrack, streamIds: ["kannu"])
        // WebRTC assumes 300 kbit/s until it has measured the link, and VideoToolbox, having
        // spent seconds of that on a share's first picture, drops the pictures after it.
        connection.setBweMinBitrateBps(nil, currentBitrateBps: Self.assumedBitrate, maxBitrateBps: nil)
        var link = Link(connection: connection, observer: observer)
        if offering {
            let both = LKRTCRtpTransceiverInit()
            both.direction = .sendRecv
            if let transceiver = connection.addTransceiver(of: .video, init: both) {
                link.screen = screen(on: transceiver, link: id)
            }
        }
        links[id] = link
        return link
    }

    /// An answering link uses the video section its offer made: a transceiver added here
    /// would get a section of its own. An offer without one leaves the link without a screen.
    private func adoptScreen(of link: Link, named id: String) {
        guard links[id]?.connection === link.connection,
            let transceiver = link.connection.transceivers.first(where: { $0.mediaType == .video && !$0.isStopped })
        else { return }
        var refusal: NSError?
        transceiver.setDirection(.sendRecv, error: &refusal)
        links[id]?.screen = screen(on: transceiver, link: id)
    }

    /// Readies a video section to carry a screen either way, this device's from now if it
    /// shares.
    private func screen(on transceiver: LKRTCRtpTransceiver, link id: String) -> Screen {
        if let factory { try? transceiver.setCodecPreferences(Self.screenCodecs(of: factory), error: ()) }
        let renderer = ScreenRenderer(link: id, timeout: options.screenTimeout, reporter: reporter)
        let track = transceiver.receiver.track as? LKRTCVideoTrack
        track?.add(renderer)
        // Left unset, the encoder plans for 60 pictures a second, and VideoToolbox then drops
        // more of the pictures that follow a large one.
        let sending = transceiver.sender.parameters
        sending.encodings.first?.maxFramerate = 30
        transceiver.sender.parameters = sending
        transceiver.sender.track = share?.track
        return Screen(sender: transceiver.sender, track: track, renderer: renderer)
    }

    /// Closes a link, if there is one by that name, and the screen it showed.
    private func drop(_ id: String) {
        guard let link = links.removeValue(forKey: id) else { return }
        if let screen = link.screen {
            screen.track?.remove(screen.renderer)
            if screen.renderer.close() { screenFeed?.yield(.screen(link: id, isOn: false)) }
        }
        link.connection.close()
    }

    @discardableResult
    private func endShare() -> Bool {
        guard let share else { return false }
        self.share = nil
        share.pump.cancel()
        for link in links.values { link.screen?.sender.track = nil }
        return true
    }

    private func sourceEnded(_ id: UUID) async {
        guard share?.id == id else { return }
        endShare()
        await options.screen?.stop()
        screenFeed?.yield(.shareEnded)
    }

    /// The local description once every candidate is in it, or after the timeout with the
    /// ones found by then.
    private func description(of link: Link) async throws -> String {
        await link.observer.gathered.wait(atMost: options.gatheringTimeout)
        guard let sdp = link.connection.localDescription?.sdp else {
            throw KannuError.other("WebRTC made no session description")
        }
        return options.loopbackOnly ? Self.keepingLoopbackCandidates(sdp) : sdp
    }

    private func forward(_ report: Report) {
        switch report {
        case .link(let update):
            guard links[update.link] != nil else { return }
            feed?.yield(update)
        case .screen(let link, let isOn):
            guard links[link] != nil else { return }
            screenFeed?.yield(.screen(link: link, isOn: isOn))
        }
    }

    private struct Link {
        let connection: LKRTCPeerConnection
        let observer: LinkObserver
        var screen: Screen?
    }

    /// The video section of a link: where this device's screen goes out and the other's
    /// comes in.
    private struct Screen {
        let sender: LKRTCRtpSender
        let track: LKRTCVideoTrack?
        let renderer: ScreenRenderer
    }

    private struct Share {
        let id: UUID
        let track: LKRTCVideoTrack
        let pump: Task<Void, Never>
    }

    // MARK: Pictures

    /// H.264 first, then VP8, with the entries that resend and protect their packets. Without
    /// the other codecs a description stays far below what one group event may carry.
    private static func screenCodecs(of factory: LKRTCPeerConnectionFactory) -> [LKRTCRtpCodecCapability] {
        let all = factory.rtpReceiverCapabilities(forKind: kLKRTCMediaStreamTrackKindVideo).codecs
        return ["H264", "VP8", "rtx", "red", "ulpfec"].flatMap { name in
            all.filter { $0.name.caseInsensitiveCompare(name) == .orderedSame }
        }
    }

    /// A decoded picture as a pixel buffer: the hardware decoder's own, or a copy of the
    /// three planes a software decoder made.
    fileprivate static func screenFrame(of buffer: any LKRTCVideoFrameBuffer) -> ScreenFrame? {
        if let native = buffer as? LKRTCCVPixelBuffer, !native.requiresCropping(),
            !native.requiresScaling(toWidth: native.width, height: native.height)
        {
            return ScreenFrame(native.pixelBuffer)
        }
        let planes = buffer.toI420()
        var made: CVPixelBuffer?
        let attributes = [kCVPixelBufferIOSurfacePropertiesKey: [:] as CFDictionary] as CFDictionary
        guard
            CVPixelBufferCreate(
                nil, Int(planes.width), Int(planes.height), kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
                attributes, &made) == kCVReturnSuccess, let made
        else { return nil }
        CVPixelBufferLockBaseAddress(made, [])
        defer { CVPixelBufferUnlockBaseAddress(made, []) }
        guard let y = CVPixelBufferGetBaseAddressOfPlane(made, 0), let uv = CVPixelBufferGetBaseAddressOfPlane(made, 1)
        else { return nil }
        LKRTCYUVHelper.i420(
            toNV12: planes.dataY, srcStrideY: planes.strideY, srcU: planes.dataU, srcStrideU: planes.strideU,
            srcV: planes.dataV, srcStrideV: planes.strideV, dstY: y.assumingMemoryBound(to: UInt8.self),
            dstStrideY: Int32(CVPixelBufferGetBytesPerRowOfPlane(made, 0)),
            dstUV: uv.assumingMemoryBound(to: UInt8.self),
            dstStrideUV: Int32(CVPixelBufferGetBytesPerRowOfPlane(made, 1)), width: planes.width,
            height: planes.height)
        return ScreenFrame(made)
    }

    /// What a picture of three planes, as a software decoder makes them, reaches a view as.
    /// For the tests, which cannot build a WebRTC buffer themselves.
    static func screenFrame(width: Int, height: Int, y: [UInt8], u: [UInt8], v: [UInt8]) -> ScreenFrame? {
        let buffer = LKRTCMutableI420Buffer(width: Int32(width), height: Int32(height))
        let (chromaWidth, chromaHeight) = (Int(buffer.chromaWidth), Int(buffer.chromaHeight))
        guard y.count == width * height, u.count == chromaWidth * chromaHeight, v.count == u.count else { return nil }
        func fill(_ plane: UnsafeMutablePointer<UInt8>, stride: Int32, from values: [UInt8], width: Int, height: Int) {
            for row in 0..<height {
                for column in 0..<width { plane[row * Int(stride) + column] = values[row * width + column] }
            }
        }
        fill(buffer.mutableDataY, stride: buffer.strideY, from: y, width: width, height: height)
        fill(buffer.mutableDataU, stride: buffer.strideU, from: u, width: chromaWidth, height: chromaHeight)
        fill(buffer.mutableDataV, stride: buffer.strideV, from: v, width: chromaWidth, height: chromaHeight)
        return screenFrame(of: buffer)
    }

    // MARK: Platform

    private static let ssl = LKRTCInitializeSSL()
    private static let assumedBitrate: NSNumber = 1_500_000

    private static func microphoneAllowed() async -> Bool {
        switch AVCaptureDevice.authorizationStatus(for: .audio) {
        case .authorized: true
        case .notDetermined: await AVCaptureDevice.requestAccess(for: .audio)
        default: false
        }
    }

    /// On the iPhone the app owns the audio session: WebRTC's engine uses whatever is active.
    /// The Mac has no audio session.
    private static func setAudioSession(active: Bool) throws {
        #if os(iOS)
        let session = LKRTCAudioSession.sharedInstance()
        session.lockForConfiguration()
        defer { session.unlockForConfiguration() }
        if active {
            try session.setCategory(
                .playAndRecord, mode: .voiceChat, options: [.defaultToSpeaker, .allowBluetoothHFP])
        }
        try session.setActive(active)
        #endif
    }

    static func keepingLoopbackCandidates(_ sdp: String) -> String {
        sdp.components(separatedBy: "\r\n").filter { line in
            guard line.hasPrefix("a=candidate:") else { return true }
            let fields = line.split(separator: " ")
            return fields.count > 4 && (fields[4] == "127.0.0.1" || fields[4] == "::1")
        }.joined(separator: "\r\n")
    }
}

private enum Report: Sendable {
    case link(CallLinkUpdate)
    case screen(link: String, isOn: Bool)
}

/// WebRTC calls its delegate on its own thread; this hands the two changes the engine needs on.
private final class LinkObserver: NSObject, LKRTCPeerConnectionDelegate, Sendable {
    let gathered = Gate()
    private let link: String
    private let reporter: AsyncStream<Report>.Continuation

    init(link: String, reporter: AsyncStream<Report>.Continuation) {
        self.link = link
        self.reporter = reporter
    }

    func peerConnection(_ peerConnection: LKRTCPeerConnection, didChange newState: LKRTCPeerConnectionState) {
        let state: CallLinkState
        switch newState {
        case .connected: state = .connected
        case .failed: state = .failed
        // WebRTC keeps trying a link that lost its packets, and reports failed when it gives up.
        case .connecting, .disconnected: state = .connecting
        default: return
        }
        reporter.yield(.link(CallLinkUpdate(link: link, state: state)))
    }

    func peerConnection(_ peerConnection: LKRTCPeerConnection, didChange newState: LKRTCIceGatheringState) {
        if newState == .complete { gathered.open() }
    }

    func peerConnection(_ peerConnection: LKRTCPeerConnection, didChange stateChanged: LKRTCSignalingState) {}
    func peerConnection(_ peerConnection: LKRTCPeerConnection, didAdd stream: LKRTCMediaStream) {}
    func peerConnection(_ peerConnection: LKRTCPeerConnection, didRemove stream: LKRTCMediaStream) {}
    func peerConnectionShouldNegotiate(_ peerConnection: LKRTCPeerConnection) {}
    func peerConnection(_ peerConnection: LKRTCPeerConnection, didChange newState: LKRTCIceConnectionState) {}
    func peerConnection(_ peerConnection: LKRTCPeerConnection, didGenerate candidate: LKRTCIceCandidate) {}
    func peerConnection(_ peerConnection: LKRTCPeerConnection, didRemove candidates: [LKRTCIceCandidate]) {}
    func peerConnection(_ peerConnection: LKRTCPeerConnection, didOpen dataChannel: LKRTCDataChannel) {}
}

/// Takes a link's decoded pictures on WebRTC's thread, hands them to whoever draws them and
/// says when they begin and when they stopped coming.
private final class ScreenRenderer: NSObject, LKRTCVideoRenderer, @unchecked Sendable {
    private let link: String
    private let timeout: Duration
    private let reporter: AsyncStream<Report>.Continuation
    private let lock = NSLock()
    private var readers: [UUID: AsyncStream<ScreenFrame>.Continuation] = [:]
    private var newest: ScreenFrame?
    private var newestAt = ContinuousClock.now
    private var isOn = false
    private var isClosed = false

    init(link: String, timeout: Duration, reporter: AsyncStream<Report>.Continuation) {
        self.link = link
        self.timeout = timeout
        self.reporter = reporter
    }

    func setSize(_ size: CGSize) {}

    func renderFrame(_ frame: LKRTCVideoFrame?) {
        guard let frame, let picture = WebRTCCallEngine.screenFrame(of: frame.buffer) else { return }
        lock.withLock {
            guard !isClosed else { return }
            newest = picture
            newestAt = .now
            if !isOn {
                isOn = true
                reporter.yield(.screen(link: link, isOn: true))
                watch()
            }
            for reader in readers.values { reader.yield(picture) }
        }
    }

    /// A reader gets the newest picture at once: a screen that stands still sends one a second.
    func pictures() -> AsyncStream<ScreenFrame> {
        let (stream, continuation) = AsyncStream.makeStream(of: ScreenFrame.self, bufferingPolicy: .bufferingNewest(1))
        let id = UUID()
        continuation.onTermination = { [weak self] _ in
            guard let self else { return }
            self.lock.withLock { self.readers[id] = nil }
        }
        let isOpen = lock.withLock {
            guard !isClosed else { return false }
            readers[id] = continuation
            if let newest { continuation.yield(newest) }
            return true
        }
        // Finishing calls onTermination, which takes the lock.
        if !isOpen { continuation.finish() }
        return stream
    }

    /// Ends every reader's stream. True when the screen was on.
    func close() -> Bool {
        let (wasOn, ending) = lock.withLock {
            defer {
                isClosed = true
                isOn = false
                newest = nil
                readers = [:]
            }
            return (isOn, Array(readers.values))
        }
        ending.forEach { $0.finish() }
        return wasOn
    }

    private func watch() {
        Task { [weak self, timeout] in
            var wait = timeout
            while true {
                try? await Task.sleep(for: wait)
                guard let self, let next = self.untilOff() else { return }
                wait = next
            }
        }
    }

    /// How long the newest picture still keeps the screen on. Nil once it is off, which this
    /// reports.
    private func untilOff() -> Duration? {
        lock.withLock {
            guard isOn, !isClosed else { return nil }
            let idle = ContinuousClock.now - newestAt
            if idle < timeout { return timeout - idle }
            isOn = false
            newest = nil
            reporter.yield(.screen(link: link, isOn: false))
            return nil
        }
    }
}

/// Puts a share's pictures into WebRTC, and the last one again while nothing new comes.
private final class ScreenFeed: @unchecked Sendable {
    private let source: LKRTCVideoSource
    private let capturer: LKRTCVideoCapturer
    private let lock = NSLock()
    private var last: ScreenFrame?
    private var lastSentAt = ContinuousClock.now
    private var lastNewAt = ContinuousClock.now
    /// VideoToolbox drops the pictures that follow a large one, by their number and not by
    /// the time between them: of a still screen sent once a second nothing arrived for many
    /// seconds. Ten a second for a while after each new picture get it past that.
    private static let catchUpTime = Duration.seconds(3)
    private static let catchUpInterval = Duration.milliseconds(100)

    init(source: LKRTCVideoSource) {
        self.source = source
        capturer = LKRTCVideoCapturer(delegate: source)
    }

    func send(_ picture: ScreenFrame) {
        lock.withLock {
            last = picture
            lastNewAt = .now
            push(picture)
        }
    }

    /// Sends the last picture again if none went out for the interval, or for the shorter one
    /// that holds right after a new picture. Returns how long until the next look is due.
    func refresh(every interval: Duration) -> Duration {
        lock.withLock {
            let now = ContinuousClock.now
            let due = now - lastNewAt < Self.catchUpTime ? min(interval, Self.catchUpInterval) : interval
            let idle = now - lastSentAt
            if idle < due { return due - idle }
            if let last { push(last) }
            return due
        }
    }

    private func push(_ picture: ScreenFrame) {
        lastSentAt = .now
        let frame = LKRTCVideoFrame(
            buffer: LKRTCCVPixelBuffer(pixelBuffer: picture.pixelBuffer), rotation: ._0,
            timeStampNs: Int64(DispatchTime.now().uptimeNanoseconds))
        source.capturer(capturer, didCapture: frame)
    }
}

/// Opens once; everyone waiting, before or after, goes on.
private final class Gate: Sendable {
    private let stream: AsyncStream<Void>
    private let continuation: AsyncStream<Void>.Continuation

    init() {
        (stream, continuation) = AsyncStream.makeStream(of: Void.self)
    }

    func open() {
        continuation.finish()
    }

    func wait(atMost timeout: Duration) async {
        let stream = self.stream
        await withTaskGroup(of: Void.self) { group in
            group.addTask { for await _ in stream {} }
            group.addTask { try? await Task.sleep(for: timeout) }
            await group.next()
            group.cancelAll()
        }
    }
}

extension LKRTCPeerConnection {
    private static let noConstraints = LKRTCMediaConstraints(mandatoryConstraints: nil, optionalConstraints: nil)

    fileprivate func offer() async throws -> String {
        try await withCheckedThrowingContinuation { continuation in
            offer(for: Self.noConstraints) { description, error in
                continuation.resume(with: Self.result(description, error))
            }
        }
    }

    fileprivate func answer() async throws -> String {
        try await withCheckedThrowingContinuation { continuation in
            answer(for: Self.noConstraints) { description, error in
                continuation.resume(with: Self.result(description, error))
            }
        }
    }

    fileprivate func setLocal(_ description: LKRTCSessionDescription) async throws {
        try await withCheckedThrowingContinuation { (continuation: CheckedContinuation<Void, Error>) in
            setLocalDescription(description) { error in
                continuation.resume(with: error.map { .failure(KannuError.other($0.localizedDescription)) } ?? .success(()))
            }
        }
    }

    fileprivate func setRemote(_ description: LKRTCSessionDescription) async throws {
        try await withCheckedThrowingContinuation { (continuation: CheckedContinuation<Void, Error>) in
            setRemoteDescription(description) { error in
                continuation.resume(with: error.map { .failure(KannuError.other($0.localizedDescription)) } ?? .success(()))
            }
        }
    }

    fileprivate func audioCounters() async -> WebRTCCallEngine.AudioCounters {
        await withCheckedContinuation { continuation in
            statistics { report in
                var counters = WebRTCCallEngine.AudioCounters(packetsSent: 0, packetsReceived: 0)
                for entry in report.statistics.values where entry.values["kind"] as? String == "audio" {
                    if entry.type == "outbound-rtp" {
                        counters.packetsSent += (entry.values["packetsSent"] as? NSNumber)?.intValue ?? 0
                    } else if entry.type == "inbound-rtp" {
                        counters.packetsReceived += (entry.values["packetsReceived"] as? NSNumber)?.intValue ?? 0
                    }
                }
                continuation.resume(returning: counters)
            }
        }
    }

    private static func result(_ description: LKRTCSessionDescription?, _ error: Error?) -> Result<String, Error> {
        if let description { return .success(description.sdp) }
        return .failure(KannuError.other(error?.localizedDescription ?? "WebRTC made no session description"))
    }
}
