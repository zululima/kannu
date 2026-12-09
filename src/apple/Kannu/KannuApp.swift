import KannuCore
import SwiftUI

@main
struct KannuApp: App {
    @State private var session = SessionModel {
        try KannuClient(configuration: .standard(testRelay: KannuApp.testRelay))
    }
    @Environment(\.scenePhase) private var scenePhase

    var body: some Scene {
        WindowGroup {
            RootView(session: session)
                .onChange(of: scenePhase) { _, phase in
                    guard phase == .active else { return }
                    Task { await session.becameActive() }
                }
        }
        #if os(macOS)
        .defaultSize(width: 900, height: 600)
        #endif
    }

    /// Read from the launch arguments alone, so no stored setting leaves the app on a test relay.
    nonisolated private static var testRelay: String? {
        #if DEBUG
        UserDefaults.standard.volatileDomain(forName: UserDefaults.argumentDomain)[
            KannuConfiguration.testRelayArgument] as? String
        #else
        nil
        #endif
    }
}
