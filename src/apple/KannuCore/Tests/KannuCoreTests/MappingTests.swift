import Foundation
import MarmotKit
import Testing

@testable import KannuCore

private let noMarkdown = MarkdownDocumentFfi(blocks: [], truncated: false, blankLinesBefore: Data())

private func record(
    id: String = "m1", kind: UInt64 = 9, direction: String = "received", text: String = "hi",
    source: String? = nil, system: GroupSystemEventFfi? = nil, deleted: Bool = false,
    invalidation: String? = nil, confirmed: Bool = false
) -> TimelineMessageRecordFfi {
    TimelineMessageRecordFfi(
        clientToken: nil, hasReports: false, poll: nil, messageIdHex: id, sourceMessageIdHex: source,
        sourceEpoch: nil, retentionSeconds: nil, retentionExpiresAt: nil, direction: direction,
        groupIdHex: "g1", sender: "alice", plaintext: text, contentTokens: noMarkdown, kind: kind, tags: [],
        sticker: nil, timelineAt: 1_800_000_000, receivedAt: 1_800_000_001, replyToMessageIdHex: nil,
        replyPreview: nil, thread: nil, mediaJson: nil, media: [], groupSystem: system, agentItem: nil,
        agentItemFirstEventMissing: false, reactions: TimelineReactionSummaryFfi(byEmoji: [], userReactions: []),
        edit: nil, deleted: deleted, deletionSource: .unknown, deletedByMessageIdHex: nil,
        invalidationStatus: invalidation, recipientConfirmed: confirmed, importedFrom: nil,
        historyImportProvenance: nil)
}

private func system(_ type: String) -> GroupSystemEventFfi {
    GroupSystemEventFfi(
        provenance: .authenticatedGroupState, actorDisplayName: "Alice", subjectDisplayName: "Bob",
        systemType: type, text: "ignored", actorAccountIdHex: nil, subjectAccountIdHex: nil, name: "Sauna",
        oldName: nil, oldRetentionSeconds: nil, newRetentionSeconds: nil)
}

private func step(
    _ step: OnboardingStepFfi, _ status: OnboardingStatusFfi, actions: [OnboardingActionFfi] = [],
    issues: [OnboardingIssueFfi] = []
) -> OnboardingStepStateFfi {
    OnboardingStepStateFfi(
        step: step, status: status,
        findings: issues.map {
            OnboardingFindingFfi(
                issue: $0, endpoint: nil, context: .unknown, purpose: .unknown, outcome: .unknown,
                declaredCapability: .none, actions: [], observedRevision: nil)
        },
        actions: actions, checkedAt: nil)
}

@Suite struct MappingTests {
    @Test func aReceivedTextMessageKeepsItsSenderNameAndHasNoDeliveryState() throws {
        let message = try #require(Mapping.message(record(), names: ["alice": "Alice"]))
        #expect(message.content == .text("hi"))
        #expect(message.senderName == "Alice")
        #expect(!message.isOwn)
        #expect(message.delivery == nil)
        #expect(message.sentAt == Date(timeIntervalSince1970: 1_800_000_000))
    }

    @Test func anOwnMessageIsPendingUntilARelayStoredIt() throws {
        let pending = try #require(Mapping.message(record(direction: "sent"), names: [:]))
        #expect(pending.isOwn)
        #expect(pending.delivery == .pending)
        let stored = try #require(Mapping.message(record(direction: "sent", source: "e1"), names: [:]))
        #expect(stored.delivery == .sent)
    }

    @Test func aFailedSendAPeerReactedToCountsAsSent() {
        #expect(Mapping.delivery(record(invalidation: "local_publish_failed")) == .failed)
        #expect(Mapping.delivery(record(invalidation: "local_publish_failed", confirmed: true)) == .sent)
    }

    @Test func anAppDefinedEventIsNotAChatRow() {
        #expect(Mapping.message(record(kind: 30_555, text: "call key"), names: [:]) == nil)
    }

    @Test func aDeletedMessageShowsNoText() throws {
        let message = try #require(Mapping.message(record(text: "secret", deleted: true), names: [:]))
        #expect(message.content == .deleted)
    }

    @Test func systemRowsCarryTypedEventsNotMarmotKitsEnglishText() throws {
        let added = try #require(Mapping.message(record(kind: 1210, system: system("member_added")), names: [:]))
        #expect(
            added.content
                == .system(.init(kind: .memberAdded, actorName: "Alice", subjectName: "Bob", groupName: "Sauna")))
        #expect(Mapping.systemEvent(system("something_new")).kind == .other)
    }

    @Test func memberOutcomesFoldMarmotKitsReasons() {
        func status(_ status: MemberResolutionStatusFfi) -> MemberOutcome.Status {
            Mapping.outcome(MemberResolutionOutcomeFfi(accountIdHex: "a", status: status, selectedDeviceCount: 0)).status
        }
        #expect(status(.selected) == .added)
        #expect(status(.missingKeyPackage) == .notReachable)
        #expect(status(.obsoleteKeyPackage) == .needsAppUpdate)
        #expect(status(.incompatibleKeyPackage) == .needsAppUpdate)
        #expect(status(.missingInboxRoute) == .noInboxRelay)
        #expect(status(.incomplete) == .lookupIncomplete)
    }

    @Test func incomingEventsOfAnyKindReachTheGroupEventStream() throws {
        let received = ReceivedMessageFfi(
            messageIdHex: "m9", groupIdHex: "g1", sender: "bob", senderDisplayName: nil, plaintext: "{\"k\":1}",
            contentTokens: noMarkdown, kind: 30_555, tags: [MessageTagFfi(values: ["call", "c1"])], sticker: nil,
            sourceEpoch: 3, retentionSeconds: nil, retentionExpiresAt: nil, recordedAt: 1_800_000_000,
            receivedAt: 1_800_000_002)
        let event = try #require(
            Mapping.groupEvent(
                .messageReceived(
                    received: RuntimeMessageReceivedFfi(accountIdHex: "me", accountLabel: "me", message: received))))
        #expect(event.accountID == "me")
        #expect(event.groupID == "g1")
        guard case .message(let message) = event.payload else {
            Issue.record("not a message")
            return
        }
        #expect(message.kind == 30_555)
        #expect(message.content == "{\"k\":1}")
        #expect(message.tags == [["call", "c1"]])
        #expect(Mapping.groupEvent(.relayHealthChanged(accountIdHex: "me", accountLabel: "me")) == nil)
    }

    @Test func signInOffersOnlyTheActionsKannuBuilt() {
        let snapshot = OnboardingSnapshotFfi(
            accountIdHex: "a", recoveryEpoch: nil, revision: 7, ready: false,
            steps: [
                step(.profile, .passed),
                step(
                    .relays, .needsInput, actions: [.useRecommendedRelays, .editRelays, .retry],
                    issues: [.missing, .missing, .inspectionCompleted]),
                step(.singleDevice, .needsInput, actions: [.continueAnyway, .cancelOnboarding]),
                step(.keyPackage, .retryableFailure, actions: [.retry], issues: [.timedOut, .rateLimited]),
            ],
            proposal: nil, singleDeviceNotice: nil, cancellationPending: false, createdInboxList: nil)
        let progress = Mapping.signIn(snapshot)
        #expect(progress.revision == 7)
        #expect(progress.needsUser)
        #expect(progress.steps.map(\.kind) == [.profile, .relays, .deviceNotice, .keyPackage])
        #expect(progress.steps[1].actions == [.useRecommendedRelays, .retry])
        #expect(progress.steps[1].problems == [.missing])
        #expect(progress.steps[2].actions == [.continueAnyway])
        #expect(progress.steps[3].status == .failed)
        #expect(progress.steps[3].problems == [.unreachable, .refused])
    }

    @Test func aSignInBeingCancelledIsNotReady() {
        let snapshot = OnboardingSnapshotFfi(
            accountIdHex: "a", recoveryEpoch: nil, revision: 1, ready: true, steps: [], proposal: nil,
            singleDeviceNotice: nil, cancellationPending: true, createdInboxList: nil)
        #expect(!Mapping.signIn(snapshot).isReady)
    }

    @Test func aRelayProposalListsEachRelayOnce() {
        let proposal = OnboardingRepairProposalFfi(
            step: .relays, revision: 2, previousEventId: nil, readRelays: ["wss://a", "wss://b"],
            writeRelays: ["wss://b", "wss://c"], profile: nil, follows: nil, relayRepair: nil, inconclusive: true)
        let snapshot = OnboardingSnapshotFfi(
            accountIdHex: "a", recoveryEpoch: nil, revision: 2, ready: false, steps: [], proposal: proposal,
            singleDeviceNotice: nil, cancellationPending: false, createdInboxList: nil)
        let mapped = Mapping.signIn(snapshot).proposal
        #expect(mapped?.relays == ["wss://a", "wss://b", "wss://c"])
        #expect(mapped?.isInconclusive == true)
    }

    @Test func marmotKitErrorsBecomeErrorsTheAppHasWordsFor() {
        #expect(Mapping.error(MarmotKitError.RuntimeBusy) as? KannuError == .storageBusy)
        #expect(Mapping.error(MarmotKitError.ChatPresentationNotReady) as? KannuError == .notReady)
        #expect(Mapping.error(MarmotKitError.DuplicateIdentity(account: "a")) as? KannuError == .accountAlreadyOnDevice)
        #expect(Mapping.error(KannuError.invalidSecretKey) as? KannuError == .invalidSecretKey)
    }
}
