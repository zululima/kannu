import Foundation
import Observation

/// What the app shows first: nothing yet, the welcome screen, the checks on an existing key,
/// or the chats of the account on this device.
@MainActor
@Observable
public final class SessionModel {
    public enum Phase {
        case loading
        /// The storage could not be opened.
        case unavailable(KannuError)
        case welcome
        case signingIn(SignInModel)
        case ready(Account)
    }

    public private(set) var phase: Phase = .loading
    /// Nil once the account's relay lists and KeyPackage are published.
    public private(set) var pendingSetup: AccountSetupState?
    public private(set) var isWorking = false
    public var error: KannuError?
    public private(set) var service: (any ChatService)?

    @ObservationIgnored private let makeService: @Sendable () async throws -> any ChatService
    @ObservationIgnored private var setupWatch: Task<Void, Never>?
    @ObservationIgnored private let setupPollInterval: Duration

    public init(
        setupPollInterval: Duration = .seconds(1),
        makeService: @escaping @Sendable () async throws -> any ChatService
    ) {
        self.setupPollInterval = setupPollInterval
        self.makeService = makeService
    }

    public func load() async {
        guard service == nil else { return }
        do {
            let service = try await makeService()
            try await service.start()
            self.service = service
            try await showFirstAccount()
        } catch {
            phase = .unavailable(Self.kannuError(error))
        }
    }

    public func createAccount() async {
        await work { service in
            let account = try await service.createAccount()
            self.enter(account)
        }
    }

    public func signIn(secretKey: String) async {
        await work { service in
            let progress = try await service.beginSignIn(secretKey: secretKey)
            self.showSignIn(progress, service: service)
        }
    }

    public func becameActive() async {
        await service?.connectivityRestored()
    }

    private func showFirstAccount() async throws {
        guard let service else { return }
        guard let account = try await service.accounts().first else {
            phase = .welcome
            return
        }
        if let progress = try await service.pendingSignIn(accountID: account.id) {
            showSignIn(progress, service: service)
        } else {
            enter(account)
        }
    }

    private func showSignIn(_ progress: SignInProgress, service: any ChatService) {
        let model = SignInModel(progress: progress, service: service)
        model.onFinished = { [weak self] in
            Task { await self?.signInEnded() }
        }
        phase = .signingIn(model)
    }

    private func signInEnded() async {
        do {
            try await showFirstAccount()
        } catch {
            self.error = Self.kannuError(error)
            phase = .welcome
        }
    }

    private func enter(_ account: Account) {
        phase = .ready(account)
        CallLog.note("signed in as \(account.npub)")
        setupWatch?.cancel()
        setupWatch = Task { [weak self] in await self?.watchSetup(of: account) }
    }

    private func watchSetup(of account: Account) async {
        while !Task.isCancelled, let service {
            guard let state = try? await service.setupState(of: account) else { return }
            CallLog.note("account setup is \(state)")
            pendingSetup = state == .networkReady ? nil : state
            if state == .networkReady || state == .recoveryRequired { return }
            try? await Task.sleep(for: setupPollInterval)
        }
    }

    private func work(_ body: (any ChatService) async throws -> Void) async {
        guard let service, !isWorking else { return }
        isWorking = true
        defer { isWorking = false }
        do {
            try await body(service)
        } catch {
            self.error = Self.kannuError(error)
        }
    }

    static func kannuError(_ error: Error) -> KannuError {
        (error as? KannuError) ?? .other(String(describing: error))
    }
}
