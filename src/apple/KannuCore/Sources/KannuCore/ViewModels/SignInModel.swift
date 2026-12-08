import Foundation
import Observation

/// Shows MarmotKit's checks on an existing key and passes on the user's answers. MarmotKit
/// publishes nothing for the key before the user approves it.
@MainActor
@Observable
public final class SignInModel {
    public private(set) var progress: SignInProgress
    public private(set) var isWorking = false
    public var error: KannuError?

    @ObservationIgnored var onFinished: (() -> Void)?
    @ObservationIgnored private let service: any ChatService
    @ObservationIgnored private var hasFinished = false

    public init(progress: SignInProgress, service: any ChatService) {
        self.progress = progress
        self.service = service
    }

    /// Follows the checks until the view goes away.
    public func run() async {
        await withTaskGroup(of: Void.self) { group in
            group.addTask { await self.observe() }
            group.addTask { await self.resume() }
        }
    }

    public func perform(_ command: SignInCommand) async {
        guard !isWorking else { return }
        isWorking = true
        do {
            install(try await service.performSignIn(command, on: progress))
            isWorking = false
            if !progress.needsUser { await resume() }
        } catch {
            isWorking = false
            self.error = SessionModel.kannuError(error)
        }
    }

    public func cancel() async {
        guard !isWorking else { return }
        isWorking = true
        defer { isWorking = false }
        do {
            try await service.cancelSignIn(accountID: progress.accountID)
            finish()
        } catch {
            self.error = SessionModel.kannuError(error)
        }
    }

    private func observe() async {
        guard let updates = try? await service.signInUpdates(accountID: progress.accountID) else { return }
        for await update in updates { install(update) }
    }

    private func resume() async {
        guard !isWorking, !progress.isReady else { return }
        isWorking = true
        defer { isWorking = false }
        do {
            install(try await service.continueSignIn(accountID: progress.accountID))
        } catch {
            self.error = SessionModel.kannuError(error)
        }
    }

    private func install(_ update: SignInProgress) {
        guard update.revision >= progress.revision else { return }
        progress = update
        if update.isReady { finish() }
    }

    private func finish() {
        guard !hasFinished else { return }
        hasFinished = true
        onFinished?()
    }
}
