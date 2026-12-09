import Foundation
import MarmotKit
import Testing

@testable import KannuCore

/// Talks to the public relays in `KannuConfiguration.defaultRelays`, so it runs only when
/// KANNU_RELAY_TESTS=1 is in the environment. KANNU_TEST_RELAYS, a comma-separated list, tries
/// other relays instead. Every key is made here and thrown away; the accounts publish
/// MarmotKit's generated pseudonym as their only profile data.
@Suite(.enabled(if: ProcessInfo.processInfo.environment["KANNU_RELAY_TESTS"] == "1"), .serialized)
struct RelayIntegrationTests {
    @Test(.timeLimit(.minutes(5)))
    func twoAccountsChatInAGroup() async throws {
        let roots = try TestRoots()
        defer { roots.remove() }
        let alice = try KannuClient(configuration: roots.configuration("alice"), secretStore: MemorySecretStore())
        let bob = try KannuClient(configuration: roots.configuration("bob"), secretStore: MemorySecretStore())
        do {
            try await chat(alice: alice, bob: bob)
        } catch {
            try? await alice.close()
            try? await bob.close()
            throw error
        }
        try await alice.close()
        try await bob.close()
    }

    private func chat(alice: KannuClient, bob: KannuClient) async throws {
        let log = StageLog()
        try await alice.start()
        try await bob.start()
        let aliceAccount = try await alice.createAccount()
        let bobAccount = try await bob.createAccount()
        log.stage("both accounts created on this device")

        try await waitUntil("Alice's account is published") {
            try await alice.setupState(of: aliceAccount) == .networkReady
        }
        try await waitUntil("Bob's account is published") {
            try await bob.setupState(of: bobAccount) == .networkReady
        }
        log.stage("both accounts published their relay lists and KeyPackage")

        // Asked over a socket of the test's own, so the answer does not come from MarmotKit.
        var holdingAll = 0
        for relay in TestRoots.relays {
            do {
                let kinds = try await eventKinds(by: aliceAccount.id, kinds: [10002, 10050, 30443], on: relay)
                log.stage("\(relay) holds Alice's events of kinds \(kinds.sorted())")
                if kinds == [10002, 10050, 30443] { holdingAll += 1 }
            } catch {
                log.stage("\(relay) could not be asked: \(error.localizedDescription)")
            }
        }
        #expect(holdingAll > 0, "no relay holds Alice's relay lists and KeyPackage")

        let bobChats = Latest(try await bob.chats(of: bobAccount))
        let bobEvents = Collected(await bob.groupEvents())

        let creation = try await alice.createGroup(named: "Kannu relay test", members: [], account: aliceAccount)
        let groupID = try #require(creation.groupID)
        let invitee = try await alice.resolveMember(bobAccount.npub)
        #expect(invitee.id == bobAccount.id)
        let outcomes = try await alice.invite([invitee], toGroup: groupID, account: aliceAccount)
        #expect(outcomes == [MemberOutcome(id: bobAccount.id, status: .added)])
        log.stage("Alice created the group and invited Bob by npub: \(outcomes.map(\.status))")

        try await waitUntil("Bob sees the invitation") {
            await bobChats.value?.contains { $0.id == groupID && $0.isInvitation } == true
        }
        log.stage("Bob's chat list shows the invitation")
        try await bob.acceptInvitation(toGroup: groupID, account: bobAccount)
        try await waitUntil("Bob's chat list shows the group as joined") {
            await bobChats.value?.contains { $0.id == groupID && !$0.isInvitation } == true
        }
        log.stage("Bob accepted")

        let aliceView = Latest(try await alice.conversation(inGroup: groupID, account: aliceAccount))
        let bobView = Latest(try await bob.conversation(inGroup: groupID, account: bobAccount))
        try await waitUntil("both may send") {
            let aliceMay = await aliceView.value?.canSend == true
            let bobMay = await bobView.value?.canSend == true
            return aliceMay && bobMay
        }

        let fromAlice = "Moi Bob \(UUID().uuidString.prefix(8))"
        try await alice.sendText(fromAlice, toGroup: groupID, account: aliceAccount)
        try await waitUntil("Bob reads Alice's message") {
            await bobView.value?.messages.contains {
                $0.content == .text(fromAlice) && $0.senderID == aliceAccount.id && !$0.isOwn
            } == true
        }
        log.stage("Alice's text reached Bob")

        let fromBob = "Moi Alice \(UUID().uuidString.prefix(8))"
        try await bob.sendText(fromBob, toGroup: groupID, account: bobAccount)
        try await waitUntil("Alice reads Bob's message") {
            await aliceView.value?.messages.contains {
                $0.content == .text(fromBob) && $0.senderID == bobAccount.id && !$0.isOwn
            } == true
        }
        log.stage("Bob's text reached Alice")
        try await waitUntil("Alice's own message is marked sent") {
            await aliceView.value?.messages.contains { $0.content == .text(fromAlice) && $0.delivery == .sent } == true
        }
        try await waitUntil("Bob's chat list previews the newest message") {
            await bobChats.value?.first { $0.id == groupID }?.preview?.content == .text(fromBob)
        }

        // What voice, screen sharing and the map will use: an app-defined event in the group.
        let customKind: UInt64 = 4242
        try await alice.sendGroupEvent(
            kind: customKind, content: "{\"probe\":true}", tags: [["t", "kannu-test"]], toGroup: groupID,
            account: aliceAccount)
        try await waitUntil("Bob's event stream delivers the app-defined event") {
            await bobEvents.values.contains {
                guard $0.groupID == groupID, case .message(let message) = $0.payload else { return false }
                return message.kind == customKind && message.content == "{\"probe\":true}"
                    && message.senderID == aliceAccount.id && message.tags.contains(["t", "kannu-test"])
            }
        }
        log.stage("an app-defined event reached Bob's group event stream")
        #expect(await bobEvents.values.contains {
            guard case .message(let message) = $0.payload else { return false }
            return message.kind == GroupMessage.chatKind && message.content == fromAlice
        })
        #expect(await bobView.value?.messages.contains { $0.content == .text("{\"probe\":true}") } != true)

        try await voiceRoom(
            alice: alice, bob: bob, aliceAccount: aliceAccount, bobAccount: bobAccount, groupID: groupID, log: log)
        #expect(await bobView.value?.messages.contains {
            if case .text(let text) = $0.content { text.contains("\"session\"") } else { false }
        } != true)
    }

    /// Both accounts join the group's voice room. The signalling goes through the group over
    /// the relays; the engines run without an audio device and link over loopback, as both
    /// are in this process.
    private func voiceRoom(
        alice: KannuClient, bob: KannuClient, aliceAccount: Account, bobAccount: Account, groupID: String,
        log: StageLog
    ) async throws {
        let members = try await bob.members(ofGroup: groupID, account: bobAccount)
        #expect(Set(members.map(\.id)) == [aliceAccount.id, bobAccount.id])
        let ownEvents = Collected(await alice.groupEvents())

        let options = WebRTCCallEngine.Options(stunServers: [], audio: .silent, loopbackOnly: true, screen: nil)
        let aliceEngine = WebRTCCallEngine(options: options)
        let bobEngine = WebRTCCallEngine(options: options)
        let (aliceRoom, bobRoom) = await MainActor.run {
            (
                VoiceRoomModel(account: aliceAccount, service: alice, engine: aliceEngine),
                VoiceRoomModel(account: bobAccount, service: bob, engine: bobEngine)
            )
        }
        let observing = [Task { await aliceRoom.observe() }, Task { await bobRoom.observe() }]
        defer { observing.forEach { $0.cancel() } }
        try await Task.sleep(for: .seconds(1))

        await aliceRoom.join(groupID: groupID)
        #expect(await aliceRoom.joinedGroupID == groupID)
        try await waitUntil("Bob's device sees Alice in the voice room") {
            await bobRoom.seen[groupID]?.map(\.id.accountID) == [aliceAccount.id]
        }
        log.stage("Alice joined the voice room and Bob's device saw it")

        await bobRoom.join(groupID: groupID)
        #expect(await bobRoom.joinedGroupID == groupID)
        log.stage("Bob joined the voice room")
        try await waitUntil("both devices report the link connected") {
            let atAlice = await aliceRoom.participants.map(\.link)
            let atBob = await bobRoom.participants.map(\.link)
            return atAlice == [.connected] && atBob == [.connected]
        }
        log.stage("offer and answer crossed the relays and both devices report the link connected")
        #expect(await aliceRoom.participants.map(\.id.accountID) == [bobAccount.id])
        #expect(await bobRoom.participants.map(\.id.accountID) == [aliceAccount.id])
        #expect(await aliceRoom.participants.first?.name?.isEmpty == false)

        let aliceLink = try #require(await aliceEngine.openLinks.first)
        let bobLink = try #require(await bobEngine.openLinks.first)
        try await waitUntil("audio packets arrive at both devices") {
            let atAlice = await aliceEngine.audioCounters(link: aliceLink)?.packetsReceived ?? 0
            let atBob = await bobEngine.audioCounters(link: bobLink)?.packetsReceived ?? 0
            return atAlice > 20 && atBob > 20
        }
        log.stage("audio packets arrive at both devices")
        let echoed = await ownEvents.values.contains {
            guard case .message(let message) = $0.payload else { return false }
            return message.kind == CallSignal.joinKind && message.senderID == aliceAccount.id
        }
        log.stage("MarmotKit handed Alice's device its own join back: \(echoed)")

        await bobRoom.leave()
        try await waitUntil("Alice's device sees Bob leave") { await aliceRoom.participants.isEmpty }
        log.stage("Bob left and Alice's device dropped the link")
        await aliceRoom.leave()
    }

    @Test(.timeLimit(.minutes(5)))
    func anExistingKeySignsInAndACancelledSignInLeavesNothing() async throws {
        let roots = try TestRoots()
        defer { roots.remove() }

        // The "other device": a raw MarmotKit runtime that makes the key and publishes it.
        let origin = roots.configuration("origin")
        let first = try Marmot.newWithConfiguration(
            rootPath: origin.rootPath, relayUrls: origin.relays,
            options: MarmotOptions(
                relayPolicy: origin.allowsLoopbackRelays ? .allowLoopback : nil,
                secretStore: MemorySecretStore(), deployment: marmotDeploymentNeutral()))
        try await first.start()
        let made = try await first.createIdentity(
            defaultRelays: origin.relays, bootstrapRelays: origin.relays, inboxRelays: origin.inboxRelays)
        let secretKey = try first.revealNsec(accountRef: made.label)
        try await first.shutdownAndClose()
        let log = StageLog()
        log.stage("a throwaway key exists on the relays")

        let cancelledStore = MemorySecretStore()
        let cancelled = try KannuClient(configuration: roots.configuration("cancelled"), secretStore: cancelledStore)
        try await cancelled.start()
        let begun = try await cancelled.beginSignIn(secretKey: secretKey)
        #expect(begun.accountID == made.accountIdHex)
        try await cancelled.cancelSignIn(accountID: begun.accountID)
        #expect(try await cancelled.accounts().isEmpty)
        #expect(cancelledStore.count == 0)
        try await cancelled.close()
        log.stage("a cancelled sign-in left no account and no key")

        let client = try KannuClient(configuration: roots.configuration("second"), secretStore: MemorySecretStore())
        do {
            try await client.start()
            var progress = try await client.beginSignIn(secretKey: secretKey)
            var answers: [SignInCommand] = []
            for _ in 0..<12 where !progress.isReady {
                progress = try await client.continueSignIn(accountID: progress.accountID)
                guard !progress.isReady, let step = progress.steps.first(where: { $0.status == .needsInput || $0.status == .failed })
                else { continue }
                log.stage("stopped at \(step.kind) (\(step.status)), offered \(step.actions), problems \(step.problems), other devices \(String(describing: progress.otherDevices))")
                let answer: SignInCommand
                if step.actions.contains(.continueAnyway) {
                    answer = .acknowledgeDeviceNotice
                } else if step.actions.contains(.continueWithout) {
                    answer = .continueWithout(step.kind)
                } else if step.actions.contains(.retry) {
                    answer = .retry(step.kind)
                } else {
                    Issue.record("no action Kannu supports at \(step.kind)")
                    break
                }
                answers.append(answer)
                progress = try await client.performSignIn(answer, on: progress)
            }
            #expect(progress.isReady)
            #expect(answers.contains(.acknowledgeDeviceNotice))
            let accounts = try await client.accounts()
            #expect(accounts.map(\.id) == [made.accountIdHex])
            #expect(try await client.pendingSignIn(accountID: made.accountIdHex) == nil)
            log.stage("the key signed in on a second root after \(answers)")
        } catch {
            try? await client.close()
            throw error
        }
        try await client.close()
    }
}

private struct TestRoots {
    let root: URL

    init() throws {
        root = FileManager.default.temporaryDirectory.resolvingSymlinksInPath()
            .appendingPathComponent("kannu-relay-test-\(UUID().uuidString)", isDirectory: true)
        try FileManager.default.createDirectory(
            at: root, withIntermediateDirectories: false, attributes: [.posixPermissions: 0o700])
    }

    static var relays: [String] {
        guard let list = ProcessInfo.processInfo.environment["KANNU_TEST_RELAYS"] else {
            return KannuConfiguration.defaultRelays
        }
        return list.split(separator: ",").map(String.init)
    }

    func configuration(_ name: String) -> KannuConfiguration {
        KannuConfiguration(
            rootPath: root.appendingPathComponent(name, isDirectory: true).path, relays: Self.relays,
            inboxRelays: Self.relays, discoveryRelays: Self.relays,
            allowsLoopbackRelays: Self.relays.allSatisfy { relay in
                ["127.0.0.1", "localhost"].contains(URL(string: relay)?.host ?? "")
            })
    }

    func remove() {
        try? FileManager.default.removeItem(at: root)
    }
}

private final class StageLog: Sendable {
    private let start = ContinuousClock.now

    func stage(_ text: String) {
        let seconds = (ContinuousClock.now - start).components.seconds
        print("[relay test +\(seconds)s] \(text)")
    }
}

/// The newest value of a stream, kept by a task that reads it.
private actor Latest<Value: Sendable> {
    private(set) var value: Value?
    private var task: Task<Void, Never>?

    init(_ stream: AsyncThrowingStream<Value, Error>) {
        Task { await self.read(stream) }
    }

    private func read(_ stream: AsyncThrowingStream<Value, Error>) {
        task = Task {
            do {
                for try await next in stream { self.set(next) }
            } catch {
                print("[relay test] stream failed: \(error)")
            }
        }
    }

    private func set(_ next: Value) { value = next }
}

private actor Collected<Value: Sendable> {
    private(set) var values: [Value] = []

    init(_ stream: AsyncStream<Value>) {
        Task { await self.read(stream) }
    }

    private func read(_ stream: AsyncStream<Value>) {
        Task {
            for await next in stream { self.append(next) }
        }
    }

    private func append(_ next: Value) { values.append(next) }
}

/// The kinds among `kinds` that `relay` stores for `author`, read with a plain Nostr REQ.
private func eventKinds(by author: String, kinds: [Int], on relay: String) async throws -> Set<Int> {
    let socket = URLSession.shared.webSocketTask(with: try #require(URL(string: relay)))
    socket.resume()
    defer { socket.cancel(with: .normalClosure, reason: nil) }
    let filter: [String: Any] = ["authors": [author], "kinds": kinds]
    let request = try JSONSerialization.data(withJSONObject: ["REQ", "kannu-test", filter])
    try await socket.send(.string(String(decoding: request, as: UTF8.self)))
    var found: Set<Int> = []
    while true {
        guard case .string(let text) = try await socket.receive(),
            let frame = try JSONSerialization.jsonObject(with: Data(text.utf8)) as? [Any],
            let type = frame.first as? String
        else { continue }
        if type == "EVENT", frame.count > 2, let event = frame[2] as? [String: Any], let kind = event["kind"] as? Int {
            found.insert(kind)
        } else if type == "EOSE" || type == "CLOSED" {
            return found
        }
    }
}

private struct TimedOut: Error, CustomStringConvertible {
    let stage: String
    var description: String { "timed out waiting until \(stage)" }
}

private func waitUntil(
    _ stage: String, seconds: Int = 60, _ condition: () async throws -> Bool
) async throws {
    let deadline = ContinuousClock.now.advanced(by: .seconds(seconds))
    while true {
        if try await condition() { return }
        guard ContinuousClock.now < deadline else { throw TimedOut(stage: stage) }
        try await Task.sleep(for: .milliseconds(100))
    }
}
