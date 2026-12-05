import KannuCore
import SwiftUI

@main
struct KannuApp: App {
    @State private var session = SessionModel {
        try KannuClient(configuration: .standard())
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
}
