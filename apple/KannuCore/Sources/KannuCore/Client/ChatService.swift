import Foundation

/// Everything the view models ask of the chat backend. `KannuClient` is the one that talks to
/// MarmotKit; tests use a fake.
public protocol ChatService: Sendable {
    func start() async throws
    func close() async throws
    /// Tells MarmotKit the network is usable again, so sends waiting on a retry go out now.
    func connectivityRestored() async

    func accounts() async throws -> [Account]
    func createAccount() async throws -> Account
    func setupState(of account: Account) async throws -> AccountSetupState

    func beginSignIn(secretKey: String) async throws -> SignInProgress
    /// The unfinished sign-in of an account, or nil when it has none.
    func pendingSignIn(accountID: String) async throws -> SignInProgress?
    func signInUpdates(accountID: String) async throws -> AsyncStream<SignInProgress>
    /// Runs the checks until they finish or need the user.
    func continueSignIn(accountID: String) async throws -> SignInProgress
    func performSignIn(_ command: SignInCommand, on progress: SignInProgress) async throws -> SignInProgress
    func cancelSignIn(accountID: String) async throws

    /// Reads an npub, a hex key, an nprofile or a `nostr:` link.
    func resolveMember(_ reference: String) async throws -> Member
    func createGroup(named name: String, members: [Member], account: Account) async throws -> GroupCreation
    func invite(_ members: [Member], toGroup groupID: String, account: Account) async throws -> [MemberOutcome]
    func acceptInvitation(toGroup groupID: String, account: Account) async throws
    func declineInvitation(toGroup groupID: String, account: Account) async throws
    /// The accounts in the group now, each once however many devices it has there.
    func members(ofGroup groupID: String, account: Account) async throws -> [GroupMember]

    func chats(of account: Account) async throws -> AsyncThrowingStream<[Chat], Error>
    func conversation(inGroup groupID: String, account: Account) async throws -> AsyncThrowingStream<Conversation, Error>
    func sendText(_ text: String, toGroup groupID: String, account: Account) async throws
    func markRead(messageID: String, inGroup groupID: String, account: Account) async throws

    /// Sends an app-defined event to the group, encrypted like any message. The voice room's
    /// events and location updates go through here.
    func sendGroupEvent(
        kind: UInt64, content: String, tags: [[String]], toGroup groupID: String, account: Account
    ) async throws
    /// Every group event of every account on this device, from the moment of the call.
    func groupEvents() async -> AsyncStream<GroupEvent>
}

public enum KannuError: Error, Sendable, Equatable {
    /// Another process holds the storage root.
    case storageBusy
    case invalidMemberReference
    case invalidSecretKey
    case accountAlreadyOnDevice
    case notReady
    /// The person or the system refused Kannu the microphone.
    case microphoneDenied
    /// The person or the system refused Kannu the screen.
    case screenRecordingDenied
    /// MarmotKit's own description, for errors the app has no wording for.
    case other(String)
}
