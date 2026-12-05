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

        public init(
            stunServers: [String] = KannuConfiguration.defaultStunServers, audio: Audio = .microphone,
            loopbackOnly: Bool = false, gatheringTimeout: Duration = .seconds(2)
        ) {
            self.stunServers = stunServers
            self.audio = audio
            self.loopbackOnly = loopbackOnly
            self.gatheringTimeout = gatheringTimeout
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
    private var feed: AsyncStream<CallLinkUpdate>.Continuation?
    /// WebRTC reports a link's states from its own thread. They pass through one stream so
    /// they reach the reader in the order they happened.
    private let reports: AsyncStream<CallLinkUpdate>
    private let reporter: AsyncStream<CallLinkUpdate>.Continuation
    private var forwarding: Task<Void, Never>?

    public init(options: Options = Options()) {
        self.options = options
        (reports, reporter) = AsyncStream.makeStream(of: CallLinkUpdate.self)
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
                for await update in reports { await self?.forward(update) }
            }
        }
        let factory = LKRTCPeerConnectionFactory(
            audioDeviceModuleType: .audioEngine, bypassVoiceProcessing: false, encoderFactory: nil,
            decoderFactory: nil, audioProcessingModule: nil)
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
        for link in links.values { link.connection.close() }
        links = [:]
        audioTrack = nil
        guard factory != nil else { return }
        factory = nil
        if options.audio == .microphone { try? Self.setAudioSession(active: false) }
    }

    public func setMuted(_ muted: Bool) async {
        audioTrack?.isEnabled = !muted
    }

    public func offer(link id: String) async throws -> String {
        let link = try open(id)
        let offer = try await link.connection.offer()
        try await link.connection.setLocal(LKRTCSessionDescription(type: .offer, sdp: offer))
        return try await description(of: link)
    }

    public func answer(link id: String, offer: String) async throws -> String {
        let link = try open(id)
        try await link.connection.setRemote(LKRTCSessionDescription(type: .offer, sdp: offer))
        let answer = try await link.connection.answer()
        try await link.connection.setLocal(LKRTCSessionDescription(type: .answer, sdp: answer))
        return try await description(of: link)
    }

    public func accept(answer: String, link id: String) async throws {
        guard let link = links[id] else { throw KannuError.other("no such link") }
        try await link.connection.setRemote(LKRTCSessionDescription(type: .answer, sdp: answer))
    }

    public func close(link id: String) async {
        links.removeValue(forKey: id)?.connection.close()
    }

    public func updates() async -> AsyncStream<CallLinkUpdate> {
        feed?.finish()
        let (stream, continuation) = AsyncStream.makeStream(of: CallLinkUpdate.self)
        feed = continuation
        return stream
    }

    func audioCounters(link id: String) async -> AudioCounters? {
        guard let link = links[id] else { return nil }
        return await link.connection.audioCounters()
    }

    var openLinks: [String] { Array(links.keys) }

    // MARK: Links

    private func open(_ id: String) throws -> Link {
        guard let factory, let audioTrack else { throw KannuError.other("the call engine is not started") }
        links.removeValue(forKey: id)?.connection.close()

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
        let link = Link(connection: connection, observer: observer)
        links[id] = link
        return link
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

    private func forward(_ update: CallLinkUpdate) {
        guard links[update.link] != nil else { return }
        feed?.yield(update)
    }

    private struct Link {
        let connection: LKRTCPeerConnection
        let observer: LinkObserver
    }

    // MARK: Platform

    private static let ssl = LKRTCInitializeSSL()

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

/// WebRTC calls its delegate on its own thread; this hands the two changes the engine needs on.
private final class LinkObserver: NSObject, LKRTCPeerConnectionDelegate, Sendable {
    let gathered = Gate()
    private let link: String
    private let reporter: AsyncStream<CallLinkUpdate>.Continuation

    init(link: String, reporter: AsyncStream<CallLinkUpdate>.Continuation) {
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
        reporter.yield(CallLinkUpdate(link: link, state: state))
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
