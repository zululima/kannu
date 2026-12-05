import Foundation
import Testing

@testable import KannuCore

@MainActor
@Suite struct SessionModelTests {
    private func session(_ service: FakeChatService) -> SessionModel {
        SessionModel(setupPollInterval: .milliseconds(5)) { service }
    }

    @Test func aDeviceWithNoAccountShowsTheWelcomeScreen() async {
        let model = session(FakeChatService())
        await model.load()
        guard case .welcome = model.phase else {
            Issue.record("expected welcome")
            return
        }
    }

    @Test func aStorageRootAnotherProcessHoldsIsReported() async {
        let model = SessionModel { throw KannuError.storageBusy }
        await model.load()
        guard case .unavailable(.storageBusy) = model.phase else {
            Issue.record("expected unavailable")
            return
        }
    }

    @Test func creatingAnAccountEntersTheChatsAndWatchesPublication() async {
        let service = FakeChatService()
        await service.set(setupStates: [.localReady, .publishing, .networkReady])
        let model = session(service)
        await model.load()
        await model.createAccount()
        guard case .ready(let account) = model.phase else {
            Issue.record("expected ready")
            return
        }
        #expect(account.id == "created")
        #expect(await eventually { model.pendingSetup == .publishing })
        #expect(await eventually { model.pendingSetup == nil })
    }

    @Test func anExistingAccountOpensWithoutTheWelcomeScreen() async {
        let service = FakeChatService()
        await service.set(accounts: [.test("alice")])
        let model = session(service)
        await model.load()
        guard case .ready(let account) = model.phase else {
            Issue.record("expected ready")
            return
        }
        #expect(account.id == "alice")
    }

    @Test func anUnfinishedSignInResumesAfterARestart() async {
        let service = FakeChatService()
        await service.set(accounts: [.test("imported")])
        await service.set(pending: .test())
        let model = session(service)
        await model.load()
        guard case .signingIn = model.phase else {
            Issue.record("expected signing in")
            return
        }
    }

    @Test func aBadSecretKeyStaysOnTheWelcomeScreenWithAnError() async {
        let model = session(FakeChatService())
        await model.load()
        await model.signIn(secretKey: "npub1abc")
        #expect(model.error == .invalidSecretKey)
        guard case .welcome = model.phase else {
            Issue.record("expected welcome")
            return
        }
    }

    @Test func aFinishedSignInEntersTheChats() async {
        let service = FakeChatService()
        await service.set(signInResults: [.test(revision: 1), .test(revision: 2, ready: true)])
        let model = session(service)
        await model.load()
        await model.signIn(secretKey: "nsec1abc")
        guard case .signingIn(let signIn) = model.phase else {
            Issue.record("expected signing in")
            return
        }
        await service.set(accounts: [.test("imported")])
        let run = Task { await signIn.run() }
        let entered = await eventually {
            if case .ready = model.phase { true } else { false }
        }
        run.cancel()
        #expect(entered)
    }
}

@MainActor
@Suite struct SignInModelTests {
    private let noticeStep = SignInProgress.Step(
        kind: .deviceNotice, status: .needsInput, actions: [.continueAnyway], problems: [])

    @Test func theChecksStopAtTheDeviceNoticeAndGoOnAfterTheAnswer() async {
        let service = FakeChatService()
        await service.set(signInResults: [
            .test(revision: 2, steps: [noticeStep]),
            .test(revision: 3),
            .test(revision: 4, ready: true),
        ])
        let model = SignInModel(progress: .test(revision: 1), service: service)
        var finished = false
        model.onFinished = { finished = true }
        let run = Task { await model.run() }
        #expect(await eventually { model.progress.revision == 2 && !model.isWorking })
        #expect(model.progress.needsUser)
        #expect(!finished)
        await model.perform(.acknowledgeDeviceNotice)
        run.cancel()
        #expect(await service.commands == [.acknowledgeDeviceNotice])
        #expect(model.progress.isReady)
        #expect(finished)
    }

    @Test func anOlderUpdateDoesNotReplaceANewerOne() async {
        let service = FakeChatService()
        await service.set(signInResults: [.test(revision: 5, steps: [noticeStep])])
        let model = SignInModel(progress: .test(revision: 1), service: service)
        let run = Task { await model.run() }
        #expect(await eventually { model.progress.revision == 5 })
        await service.push(signIn: .test(revision: 3))
        await service.push(signIn: .test(revision: 6, steps: [noticeStep]))
        #expect(await eventually { model.progress.revision == 6 })
        run.cancel()
    }

    @Test func cancellingRemovesTheAccountAndEndsTheSignIn() async {
        let service = FakeChatService()
        let model = SignInModel(progress: .test(), service: service)
        var finished = false
        model.onFinished = { finished = true }
        await model.cancel()
        #expect(await service.cancelledSignIns == ["imported"])
        #expect(finished)
    }
}

@MainActor
@Suite struct ChatListModelTests {
    @Test func invitationsAreKeptApartFromChats() async {
        let service = FakeChatService()
        let model = ChatListModel(account: .test("me"), service: service, retryInterval: .milliseconds(5))
        let observing = Task { await model.observe() }
        #expect(await eventually { await service.openChatFeeds == 1 })
        await service.push(chats: [.test("a"), .test("b", invitation: true), .test("c")])
        #expect(await eventually { model.isLoaded })
        #expect(model.chats.map(\.id) == ["a", "c"])
        #expect(model.invitations.map(\.id) == ["b"])
        observing.cancel()
    }

    @Test func aListMarmotKitIsStillPreparingIsTriedAgain() async {
        let service = FakeChatService()
        await service.set(notReadyCount: 2)
        let model = ChatListModel(account: .test("me"), service: service, retryInterval: .milliseconds(5))
        let observing = Task { await model.observe() }
        #expect(await eventually { await service.openChatFeeds == 1 })
        #expect(model.error == nil)
        observing.cancel()
    }

    @Test func acceptingAndDecliningReachTheService() async {
        let service = FakeChatService()
        let model = ChatListModel(account: .test("me"), service: service)
        await model.accept(.test("g1", invitation: true))
        await model.decline(.test("g2", invitation: true))
        #expect(await service.accepted == ["g1"])
        #expect(await service.declined == ["g2"])
        #expect(model.answering == nil)
    }

    @Test func aRefusedAnswerIsShown() async {
        let service = FakeChatService()
        await service.set(failure: .other("no"))
        let model = ChatListModel(account: .test("me"), service: service)
        await model.accept(.test("g1", invitation: true))
        #expect(model.error == .other("no"))
    }
}

@MainActor
@Suite struct ConversationModelTests {
    private func model(_ service: FakeChatService) -> ConversationModel {
        ConversationModel(account: .test("me"), groupID: "g1", service: service, retryInterval: .milliseconds(5))
    }

    @Test func sendingTrimsTheDraftAndClearsIt() async {
        let service = FakeChatService()
        let model = model(service)
        let observing = Task { await model.observe() }
        #expect(await eventually { await service.openConversationFeeds == 1 })
        await service.push(conversation: .test())
        #expect(await eventually { model.conversation != nil })
        model.draft = "  moi  \n"
        #expect(model.canSend)
        await model.send()
        #expect(await service.sentTexts == ["moi"])
        #expect(model.draft.isEmpty)
        observing.cancel()
    }

    @Test func nothingIsSentBeforeMarmotKitAllowsIt() async {
        let service = FakeChatService()
        let model = model(service)
        let observing = Task { await model.observe() }
        #expect(await eventually { await service.openConversationFeeds == 1 })
        await service.push(conversation: .test(canSend: false))
        #expect(await eventually { model.conversation != nil })
        model.draft = "moi"
        #expect(!model.canSend)
        await model.send()
        #expect(await service.sentTexts.isEmpty)
        #expect(model.draft == "moi")
        observing.cancel()
    }

    @Test func aFailedSendPutsTheTextBack() async {
        let service = FakeChatService()
        let model = model(service)
        let observing = Task { await model.observe() }
        #expect(await eventually { await service.openConversationFeeds == 1 })
        await service.push(conversation: .test())
        #expect(await eventually { model.conversation != nil })
        await service.set(failure: .other("offline"))
        model.draft = "moi"
        await model.send()
        #expect(model.draft == "moi")
        #expect(model.error == .other("offline"))
        observing.cancel()
    }

    @Test func onlyTheNewestTextMessageMovesTheReadMarker() async {
        let service = FakeChatService()
        let model = model(service)
        let observing = Task { await model.observe() }
        #expect(await eventually { await service.openConversationFeeds == 1 })
        let old = ChatMessage.test("m1")
        let newest = ChatMessage.test("m2")
        await service.push(conversation: .test(messages: [old, newest]))
        #expect(await eventually { model.conversation != nil })
        await model.appeared(old)
        await model.appeared(newest)
        await model.appeared(newest)
        #expect(await service.readMarks == ["m2"])
        observing.cancel()
    }
}

@MainActor
@Suite struct GroupModelTests {
    @Test func aKeyIsAddedOnceAndNeverYourOwn() async {
        let entry = MemberEntry(account: .test("me"), service: FakeChatService())
        entry.reference = "hello"
        #expect(await entry.add() == false)
        #expect(entry.problem == .notAKey)
        entry.reference = "npub1me"
        #expect(await entry.add() == false)
        #expect(entry.problem == .isYourself)
        entry.reference = " npub1bob "
        #expect(await entry.add())
        #expect(entry.reference.isEmpty)
        #expect(entry.problem == nil)
        entry.reference = "npub1bob"
        #expect(await entry.add() == false)
        #expect(entry.problem == .alreadyListed)
        #expect(entry.members.map(\.id) == ["bob"])
        entry.remove(entry.members[0])
        #expect(entry.members.isEmpty)
    }

    @Test func creatingAGroupAddsTheKeyStillInTheField() async {
        let service = FakeChatService()
        let model = NewGroupModel(account: .test("me"), service: service)
        #expect(!model.canCreate)
        model.name = " Sauna "
        model.entry.reference = "npub1bob"
        await model.create()
        let created = await service.createdGroups
        #expect(created.count == 1)
        #expect(created.first?.name == "Sauna")
        #expect(created.first?.members.map(\.id) == ["bob"])
        #expect(model.createdGroupID == "group-1")
        #expect(model.notAdded.isEmpty)
    }

    @Test func aTypoInTheFieldStopsTheCreation() async {
        let service = FakeChatService()
        let model = NewGroupModel(account: .test("me"), service: service)
        model.name = "Sauna"
        model.entry.reference = "bob"
        await model.create()
        #expect(await service.createdGroups.isEmpty)
        #expect(model.entry.problem == .notAKey)
    }

    @Test func noGroupIsCreatedWhenNobodyNamedCanBeAdded() async {
        let service = FakeChatService()
        await service.set(memberOutcomes: [.notReachable])
        let model = NewGroupModel(account: .test("me"), service: service)
        model.name = "Sauna"
        model.entry.reference = "npub1bob"
        await model.create()
        #expect(model.createdGroupID == nil)
        #expect(model.notAdded == [MemberOutcome(id: "bob", status: .notReachable)])
    }

    @Test func anInvitationReportsWhoCouldNotBeAdded() async {
        let service = FakeChatService()
        await service.set(memberOutcomes: [.added, .needsAppUpdate])
        let model = InviteModel(account: .test("me"), groupID: "g1", service: service)
        #expect(!model.canInvite)
        model.entry.reference = "npub1bob"
        await model.entry.add()
        model.entry.reference = "npub1carol"
        await model.invite()
        #expect(await service.invited.first?.map(\.id) == ["bob", "carol"])
        #expect(model.notAdded == [MemberOutcome(id: "carol", status: .needsAppUpdate)])
        #expect(!model.isDone)
    }
}
