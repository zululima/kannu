import Foundation
import MarmotKit

/// The one object that talks to MarmotKit: accounts, groups, sending, and the single stream of
/// incoming group events. An actor, so MarmotKit's synchronous database reads never run on
/// the main thread.
public actor KannuClient: ChatService {
    private let marmot: Marmot
    private let configuration: KannuConfiguration
    private var eventLoop: Task<Void, Never>?
    private var eventListeners: [UUID: AsyncStream<GroupEvent>.Continuation] = [:]

    /// `secretStore` replaces the platform keychain. Only tests pass one.
    public init(configuration: KannuConfiguration, secretStore: SecretStore? = nil) throws {
        self.configuration = configuration
        var deployment = marmotDeploymentNeutral()
        deployment.keychainService = configuration.keychainService
        // Kannu draws no avatars or attachments yet, so MarmotKit fetches none: each fetch
        // would show the device's address to a server a group member chose.
        let options = MarmotOptions(
            relayPolicy: configuration.allowsLoopbackRelays ? .allowLoopback : nil,
            secretStore: secretStore, attachmentAcquisitionMode: .hostManaged,
            disablePublicAvatarAcquisition: true, deployment: deployment)
        do {
            marmot = try Marmot.newWithConfiguration(
                rootPath: configuration.rootPath, relayUrls: configuration.relays, options: options)
        } catch {
            throw Mapping.error(error)
        }
    }

    public func start() async throws {
        try await mapped { try await marmot.start() }
        guard eventLoop == nil else { return }
        let subscription = marmot.subscribeEvents()
        eventLoop = Task { [weak self] in
            while let event = try? await subscription.nextCancellable() {
                if let line = Mapping.logLine(event) { CallLog.note(line) }
                guard let groupEvent = Mapping.groupEvent(event) else { continue }
                await self?.deliver(groupEvent)
            }
        }
    }

    public func close() async throws {
        eventLoop?.cancel()
        eventLoop = nil
        for listener in eventListeners.values { listener.finish() }
        eventListeners = [:]
        guard !marmot.storageIsClosed() else { return }
        try await mapped { try await marmot.shutdownAndClose() }
    }

    public func connectivityRestored() async {
        try? await marmot.notifyConnectivityRestored()
    }

    // MARK: Accounts

    public func accounts() throws -> [Account] {
        try mapped {
            try marmot.listAccounts().filter { !$0.signedOut && !$0.unlinked }.map(account)
        }
    }

    public func createAccount() async throws -> Account {
        let existing = try Set(mapped { try marmot.listAccounts() }.map(\.accountIdHex))
        let created = try await mapped {
            try await marmot.createIdentityWithProfile(
                defaultRelays: configuration.relays, bootstrapRelays: configuration.relays,
                inboxRelays: configuration.inboxRelays)
        }
        // MarmotKit joins a second call to one still publishing and answers with that account.
        guard !existing.contains(created.account.accountIdHex) else { throw KannuError.accountAlreadyOnDevice }
        return account(created.account)
    }

    public func setupState(of account: Account) throws -> AccountSetupState {
        try mapped { Mapping.setupState(try marmot.accountSetupReadiness(accountRef: account.reference)) }
    }

    // MARK: Signing in with an existing key

    public func beginSignIn(secretKey: String) async throws -> SignInProgress {
        let key = secretKey.trimmingCharacters(in: .whitespacesAndNewlines)
        // MarmotKit would take an npub too and open a read-only account.
        guard key.hasPrefix("nsec1") else { throw KannuError.invalidSecretKey }
        let options = OnboardingOptionsFfi(
            defaultRelays: configuration.relays, discoveryRelays: configuration.discoveryRelays,
            inboxRelays: configuration.inboxRelays, createMissingInboxList: false,
            passDeviceNoticeWhenNoneFound: false)
        do {
            return Mapping.signIn(try await marmot.beginOnboarding(nsec: key, options: options))
        } catch MarmotKitError.InvalidIdentity {
            throw KannuError.invalidSecretKey
        } catch {
            throw Mapping.error(error)
        }
    }

    public func pendingSignIn(accountID: String) throws -> SignInProgress? {
        let snapshot = try mapped { try marmot.onboardingSnapshot(accountRef: accountID) }
        guard let snapshot, !snapshot.ready else { return nil }
        return Mapping.signIn(snapshot)
    }

    public func signInUpdates(accountID: String) throws -> AsyncStream<SignInProgress> {
        let subscription = try mapped { try marmot.subscribeOnboarding(accountRef: accountID) }
        return AsyncStream { continuation in
            let task = Task {
                continuation.yield(Mapping.signIn(subscription.snapshot()))
                while let snapshot = try? await subscription.nextCancellable() {
                    continuation.yield(Mapping.signIn(snapshot))
                }
                continuation.finish()
            }
            continuation.onTermination = { _ in task.cancel() }
        }
    }

    public func continueSignIn(accountID: String) async throws -> SignInProgress {
        try await mapped { Mapping.signIn(try await marmot.runOnboarding(accountRef: accountID)) }
    }

    public func performSignIn(
        _ command: SignInCommand, on progress: SignInProgress
    ) async throws -> SignInProgress {
        let account = progress.accountID
        let snapshot = try await mapped {
            switch command {
            case .retry(let step):
                try await marmot.retryOnboardingStep(accountRef: account, step: Mapping.ffiStep(step))
            case .continueWithout(let step):
                try await marmot.continueOnboardingWithout(accountRef: account, step: Mapping.ffiStep(step))
            case .useRecommendedRelays(let step):
                try await marmot.proposeOnboardingRecommendedRelays(
                    accountRef: account, step: Mapping.ffiStep(step))
            case .discardProposal:
                try await marmot.cancelOnboardingRepair(accountRef: account)
            case .approveProposal:
                // An attempt MarmotKit recovered accepts approvals only with its epoch.
                if let epoch = progress.recoveryEpoch {
                    try await marmot.approveOnboardingRepairInEpoch(
                        accountRef: account, revision: progress.revision, recoveryEpoch: epoch)
                } else {
                    try await marmot.approveOnboardingRepair(accountRef: account, revision: progress.revision)
                }
            case .acknowledgeDeviceNotice:
                if let epoch = progress.recoveryEpoch {
                    try await marmot.acknowledgeOnboardingSingleDeviceInEpoch(
                        accountRef: account, revision: progress.revision, recoveryEpoch: epoch)
                } else {
                    try await marmot.acknowledgeOnboardingSingleDevice(
                        accountRef: account, revision: progress.revision)
                }
            }
        }
        return Mapping.signIn(snapshot)
    }

    public func cancelSignIn(accountID: String) async throws {
        try await mapped {
            try await marmot.cancelOnboarding(accountRef: accountID)
            // Cancelling only signs the key out. Nothing of a key the user backed out of
            // should stay on the device.
            try await marmot.removeAccount(accountRef: accountID)
        }
    }

    // MARK: Groups

    public func resolveMember(_ reference: String) throws -> Member {
        let trimmed = reference.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty, let member = try? marmot.normalizeMemberRef(memberRef: trimmed) else {
            throw KannuError.invalidMemberReference
        }
        return Member(id: member.accountIdHex, npub: member.npub)
    }

    public func createGroup(named name: String, members: [Member], account: Account) async throws -> GroupCreation {
        let result = try await mapped {
            try await marmot.createGroup(
                accountRef: account.reference, name: name, memberRefs: members.map(\.id), description: nil)
        }
        return GroupCreation(groupID: result.groupIdHex, outcomes: result.memberOutcomes.map(Mapping.outcome))
    }

    public func invite(_ members: [Member], toGroup groupID: String, account: Account) async throws -> [MemberOutcome] {
        let result = try await mapped {
            try await marmot.inviteMembers(
                accountRef: account.reference, groupIdHex: groupID, memberRefs: members.map(\.id))
        }
        return result.memberOutcomes.map(Mapping.outcome)
    }

    public func acceptInvitation(toGroup groupID: String, account: Account) async throws {
        _ = try await mapped {
            try await marmot.acceptGroupInvite(accountRef: account.reference, groupIdHex: groupID)
        }
    }

    public func declineInvitation(toGroup groupID: String, account: Account) async throws {
        _ = try await mapped {
            try await marmot.declineGroupInvite(accountRef: account.reference, groupIdHex: groupID)
        }
    }

    public func members(ofGroup groupID: String, account: Account) async throws -> [GroupMember] {
        let records = try await mapped {
            try await marmot.groupMembers(accountRef: account.reference, groupIdHex: groupID)
        }
        return records.map {
            GroupMember(
                id: $0.memberIdHex,
                displayName: marmot.displayName(accountIdHex: $0.memberIdHex)
                    ?? marmot.defaultProfilePseudonym(accountIdHex: $0.memberIdHex))
        }
    }

    // MARK: Chat list and chat

    public func chats(of account: Account) async throws -> AsyncThrowingStream<[Chat], Error> {
        let window = try await mapped {
            try await marmot.openChatListWindow(
                accountRef: account.reference, view: .chats, initialRows: Self.chatListRows)
        }
        return AsyncThrowingStream { continuation in
            let task = Task {
                do {
                    if let first = window.snapshot() {
                        continuation.yield(Mapping.chats(first, ownID: account.id))
                    }
                    while let next = try await window.nextCancellable() {
                        continuation.yield(Mapping.chats(next, ownID: account.id))
                    }
                    continuation.finish()
                } catch is CancellationError {
                    continuation.finish()
                } catch {
                    continuation.finish(throwing: Mapping.error(error))
                }
            }
            continuation.onTermination = { _ in task.cancel() }
        }
    }

    public func conversation(
        inGroup groupID: String, account: Account
    ) async throws -> AsyncThrowingStream<Conversation, Error> {
        let window = try await mapped {
            try await marmot.openConversationWindow(
                accountRef: account.reference, groupIdHex: groupID, mode: .latest, messageIdHex: nil,
                initialRows: Self.conversationRows, timeoutMs: 0)
        }
        return AsyncThrowingStream { continuation in
            let task = Task {
                do {
                    if let first = window.snapshot() {
                        continuation.yield(Mapping.conversation(first))
                    }
                    while let next = try await window.nextCancellable() {
                        continuation.yield(Mapping.conversation(next))
                    }
                    continuation.finish()
                } catch is CancellationError {
                    continuation.finish()
                } catch {
                    continuation.finish(throwing: Mapping.error(error))
                }
                await window.cancel()
            }
            continuation.onTermination = { _ in task.cancel() }
        }
    }

    public func sendText(_ text: String, toGroup groupID: String, account: Account) async throws {
        // MarmotKit records the message before any relay answers and shows it in the open
        // conversation as pending, so the chat view needs no copy of its own.
        _ = try await mapped {
            try await marmot.sendTextWithClientToken(
                accountRef: account.reference, groupIdHex: groupID, text: text, clientToken: UUID().uuidString)
        }
    }

    public func markRead(messageID: String, inGroup groupID: String, account: Account) throws {
        _ = try mapped {
            try marmot.markTimelineMessageRead(
                accountRef: account.reference, groupIdHex: groupID, messageIdHex: messageID)
        }
    }

    // MARK: Group events

    public func sendGroupEvent(
        kind: UInt64, content: String, tags: [[String]], toGroup groupID: String, account: Account
    ) async throws {
        let summary = try await mapped {
            try await marmot.sendCustomEvent(
                accountRef: account.reference, groupIdHex: groupID, kind: kind, tags: tags, content: content)
        }
        CallLog.note("MarmotKit took \(kind): \(summary.acceptDisposition), published \(summary.published)")
    }

    public func groupEvents() -> AsyncStream<GroupEvent> {
        let id = UUID()
        return AsyncStream { continuation in
            eventListeners[id] = continuation
            continuation.onTermination = { [weak self] _ in
                Task { await self?.removeListener(id) }
            }
        }
    }

    private func deliver(_ event: GroupEvent) {
        for listener in eventListeners.values { listener.yield(event) }
    }

    private func removeListener(_ id: UUID) {
        eventListeners[id] = nil
    }

    // MARK: Helpers

    /// MarmotKit's limits: a chat list window opens with at most 100 rows, a conversation
    /// window with at most 200.
    private static let chatListRows: UInt32 = 100
    private static let conversationRows: UInt32 = 200

    private func account(_ summary: AccountSummaryFfi) -> Account {
        let id = summary.accountIdHex
        return Account(
            id: id, reference: summary.label, npub: marmot.npub(accountIdHex: id) ?? id,
            displayName: marmot.displayName(accountIdHex: id) ?? marmot.defaultProfilePseudonym(accountIdHex: id))
    }

    private func mapped<T>(_ body: () throws -> T) throws -> T {
        do { return try body() } catch { throw Mapping.error(error) }
    }

    private func mapped<T: Sendable>(_ body: () async throws -> T) async throws -> T {
        do { return try await body() } catch { throw Mapping.error(error) }
    }
}
