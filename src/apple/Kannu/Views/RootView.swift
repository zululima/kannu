import KannuCore
import SwiftUI

struct RootView: View {
    @Bindable var session: SessionModel

    var body: some View {
        Group {
            switch session.phase {
            case .loading:
                ProgressView()
            case .unavailable(let error):
                ContentUnavailableView(
                    "Kannu could not open its storage", systemImage: "externaldrive.badge.xmark",
                    description: Text(error.text))
            case .welcome:
                WelcomeView(session: session)
            case .signingIn(let model):
                SignInView(model: model)
            case .ready(let account):
                if let service = session.service {
                    ChatsView(account: account, service: service, session: session)
                }
            }
        }
        .frame(minWidth: 320, minHeight: 400)
        .task { await session.load() }
        .errorAlert($session.error)
    }
}
