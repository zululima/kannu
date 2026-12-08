import Foundation
import MarmotKit

/// MarmotKit's records turned into Kannu's models. No call here touches MarmotKit's runtime.
enum Mapping {
    static func date(_ unixSeconds: UInt64) -> Date {
        Date(timeIntervalSince1970: TimeInterval(unixSeconds))
    }

    static func title(_ text: PresentationTextFfi) -> ChatTitle {
        switch text {
        case .literal(let text): .named(text)
        case .unnamedGroup(let memberCount): .unnamedGroup(memberCount: memberCount.map(Int.init))
        case .unavailableConversation: .unavailable
        }
    }

    static func setupState(_ readiness: AccountSetupReadinessFfi) -> AccountSetupState {
        switch readiness {
        case .initializing: .initializing
        case .localReady: .localReady
        case .publishing: .publishing
        case .networkReady: .networkReady
        case .recoveryRequired: .recoveryRequired
        }
    }

    static func outcome(_ outcome: MemberResolutionOutcomeFfi) -> MemberOutcome {
        let status: MemberOutcome.Status =
            switch outcome.status {
            case .selected: .added
            case .missingKeyPackage, .invalidKeyPackage: .notReachable
            case .obsoleteKeyPackage, .incompatibleKeyPackage: .needsAppUpdate
            case .missingInboxRoute: .noInboxRelay
            case .incomplete: .lookupIncomplete
            }
        return MemberOutcome(id: outcome.accountIdHex, status: status)
    }

    static func chats(_ snapshot: ChatListWindowSnapshotFfi, ownID: String) -> [Chat] {
        snapshot.rows.map { chat($0, ownID: ownID) }
    }

    static func chat(_ presented: PresentedChatRowFfi, ownID: String) -> Chat {
        let row = presented.row
        var preview: Chat.Preview?
        if case .message = presented.preview, let last = row.lastMessage,
            let content = content(
                kind: last.kind, plaintext: last.plaintext, deleted: last.deleted, system: last.groupSystem)
        {
            preview = Chat.Preview(
                senderName: last.senderDisplayName, isOwn: last.sender == ownID, content: content,
                sentAt: date(last.timelineAt))
        }
        return Chat(
            id: row.groupIdHex, title: title(presented.presentation.title),
            isInvitation: row.pendingConfirmation, preview: preview, unreadCount: Int(row.unreadCount),
            lastActivity: date(row.activitySortAt))
    }

    static func conversation(_ snapshot: ConversationWindowSnapshotFfi) -> Conversation {
        let names = Dictionary(
            snapshot.identities.map { ($0.accountIdHex, $0.displayName) }, uniquingKeysWith: { first, _ in first })
        let capabilities = snapshot.header.capabilities
        return Conversation(
            title: title(snapshot.header.selected.title),
            memberCount: snapshot.header.memberCount.map(Int.init),
            messages: snapshot.messages.compactMap { message($0.timeline, names: names) },
            isInvitation: snapshot.pendingConfirmation,
            canSend: capabilities.canSend, canInvite: capabilities.canInvite)
    }

    /// Nil for a row the chat view does not draw: an app-defined event such as a voice room's join.
    static func message(_ record: TimelineMessageRecordFfi, names: [String: String]) -> ChatMessage? {
        guard
            let content = content(
                kind: record.kind, plaintext: record.plaintext, deleted: record.deleted, system: record.groupSystem)
        else { return nil }
        let isOwn = record.direction == "sent"
        return ChatMessage(
            id: record.messageIdHex, senderID: record.sender, senderName: names[record.sender] ?? "",
            isOwn: isOwn, content: content, sentAt: date(record.timelineAt),
            delivery: isOwn ? delivery(record) : nil)
    }

    static func delivery(_ record: TimelineMessageRecordFfi) -> ChatMessage.Delivery {
        if record.sourceMessageIdHex != nil || record.recipientConfirmed { return .sent }
        if record.invalidationStatus == "local_publish_failed" { return .failed }
        return .pending
    }

    static func content(
        kind: UInt64, plaintext: String, deleted: Bool, system: GroupSystemEventFfi?
    ) -> ChatMessage.Content? {
        if let system { return .system(systemEvent(system)) }
        guard kind == GroupMessage.chatKind else { return nil }
        return deleted ? .deleted : .text(plaintext)
    }

    static func systemEvent(_ event: GroupSystemEventFfi) -> ChatMessage.SystemEvent {
        let kind: ChatMessage.SystemEvent.Kind =
            switch event.systemType {
            case "member_added": .memberAdded
            case "member_removed": .memberRemoved
            case "member_left": .memberLeft
            case "group_renamed": .groupRenamed
            default: .other
            }
        return ChatMessage.SystemEvent(
            kind: kind, actorName: event.actorDisplayName, subjectName: event.subjectDisplayName,
            groupName: event.name)
    }

    static func groupEvent(_ event: MarmotEventFfi) -> GroupEvent? {
        switch event {
        case .messageReceived(let received):
            let message = received.message
            return GroupEvent(
                accountID: received.accountIdHex, groupID: message.groupIdHex,
                payload: .message(
                    GroupMessage(
                        id: message.messageIdHex, senderID: message.sender, kind: message.kind,
                        content: message.plaintext, tags: message.tags.map(\.values),
                        sentAt: date(message.recordedAt))))
        case .groupJoined(let accountID, _, let groupID):
            return GroupEvent(accountID: accountID, groupID: groupID, payload: .joined)
        case .groupStateUpdated(let accountID, _, let groupID):
            return GroupEvent(accountID: accountID, groupID: groupID, payload: .stateChanged)
        default:
            return nil
        }
    }

    /// What the debug log keeps of an event: the group's state and MarmotKit's own faults, never
    /// a message.
    static func logLine(_ event: MarmotEventFfi) -> String? {
        switch event {
        case .groupJoined(_, _, let groupID):
            "group \(groupID.prefix(8)): joined"
        case .groupStateUpdated(_, _, let groupID):
            "group \(groupID.prefix(8)): state updated"
        case .groupEvent(_, _, let groupID, let event):
            "group \(groupID.prefix(8)): \(event)"
        case .accountError(_, _, let message):
            "account error: \(message)"
        case .epochStallEscalated(_, _, let groupID, let epoch, let arms):
            "group \(groupID.prefix(8)): stuck at epoch \(epoch) after \(arms) backfills"
        case .groupChangeSuperseded(_, _, let groupID, _, let kind, let outcome, let reason):
            "group \(groupID.prefix(8)): its \(kind) lost a race, \(outcome), \(reason)"
        default:
            nil
        }
    }

    static func signIn(_ snapshot: OnboardingSnapshotFfi) -> SignInProgress {
        SignInProgress(
            accountID: snapshot.accountIdHex, revision: snapshot.revision,
            recoveryEpoch: snapshot.recoveryEpoch, isReady: snapshot.ready && !snapshot.cancellationPending,
            steps: snapshot.steps.map(step),
            proposal: snapshot.proposal.map {
                var relays = $0.readRelays
                for relay in $0.writeRelays where !relays.contains(relay) { relays.append(relay) }
                return SignInProgress.Proposal(
                    step: stepKind($0.step), relays: relays, isInconclusive: $0.inconclusive)
            },
            otherDevices: snapshot.singleDeviceNotice.map {
                switch $0.discovery {
                case .noneFound: .noneFound
                case .otherInstallationPossible: .possible
                case .unknown: .unknown
                }
            })
    }

    static func step(_ state: OnboardingStepStateFfi) -> SignInProgress.Step {
        let status: SignInProgress.Status =
            switch state.status {
            case .pending: .pending
            case .checking, .waitingForSigner: .checking
            case .passed: .passed
            case .needsInput: .needsInput
            case .retryableFailure: .failed
            case .skipped: .skipped
            }
        let actions: [SignInProgress.Action] = state.actions.compactMap {
            switch $0 {
            case .retry: .retry
            case .continueWithout: .continueWithout
            case .useRecommendedRelays: .useRecommendedRelays
            case .continueAnyway: .continueAnyway
            default: nil
            }
        }
        var problems: [SignInProgress.Problem] = []
        for finding in state.findings {
            guard let problem = problem(finding.issue), !problems.contains(problem) else { continue }
            problems.append(problem)
        }
        return SignInProgress.Step(kind: stepKind(state.step), status: status, actions: actions, problems: problems)
    }

    static func stepKind(_ step: OnboardingStepFfi) -> SignInProgress.StepKind {
        switch step {
        case .profile: .profile
        case .follows: .follows
        case .relays: .relays
        case .inboxRelays: .inboxRelays
        case .singleDevice: .deviceNotice
        case .keyPackage: .keyPackage
        }
    }

    static func ffiStep(_ kind: SignInProgress.StepKind) -> OnboardingStepFfi {
        switch kind {
        case .profile: .profile
        case .follows: .follows
        case .relays: .relays
        case .inboxRelays: .inboxRelays
        case .deviceNotice: .singleDevice
        case .keyPackage: .keyPackage
        }
    }

    /// Nil for a finding that reports no problem.
    static func problem(_ issue: OnboardingIssueFfi) -> SignInProgress.Problem? {
        switch issue {
        case .inspectionCompleted, .otherInstallationPossible, .multiDeviceUnsupported: nil
        case .missing: .missing
        case .unreachable, .timedOut, .noUsableRoute, .discoveryIncomplete, .interrupted: .unreachable
        case .authenticationRequired, .paymentRequired, .accessRestricted, .rateLimited, .publicationFailed:
            .refused
        case .malformed, .futureDated, .invalidRelay, .retiredRelay, .unsafeRelay, .tooManyRelays: .invalid
        case .signerUnavailable, .signerRejected, .recordChanged: .other
        }
    }

    static func error(_ error: Error) -> Error {
        guard let error = error as? MarmotKitError else { return error }
        switch error {
        case .RuntimeBusy: return KannuError.storageBusy
        case .InvalidIdentity, .InvalidHex: return KannuError.invalidMemberReference
        case .DuplicateIdentity: return KannuError.accountAlreadyOnDevice
        case .ChatPresentationNotReady, .ConversationWindowNotReady: return KannuError.notReady
        default: return KannuError.other(String(describing: error))
        }
    }
}
