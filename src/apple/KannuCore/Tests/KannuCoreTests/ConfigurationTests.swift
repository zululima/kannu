import Foundation
import Testing

@testable import KannuCore

@Suite struct ConfigurationTests {
    /// An iPhone app's data lives under /var, which is a link on the Mac too.
    @Test func aStorageRootHasNoLinkInItsPath() {
        let viaLink = URL(fileURLWithPath: "/var/tmp")
        #expect(KannuConfiguration.canonicalPath(of: viaLink) == "/private/var/tmp")
    }

    @Test func aTestRelayGetsItsOwnStorageAndKeys() throws {
        let home = FileManager.default.temporaryDirectory
            .appendingPathComponent("kannu-configuration-\(UUID().uuidString)", isDirectory: true)
        defer { try? FileManager.default.removeItem(at: home) }
        let files = SupportDirectory(home)

        let normal = try KannuConfiguration.standard(fileManager: files)
        let test = try KannuConfiguration.standard(testRelay: "ws://127.0.0.1:7777", fileManager: files)

        #expect(normal.rootPath.hasSuffix("/Kannu/marmot"))
        #expect(normal.relays == KannuConfiguration.defaultRelays)
        #expect(!normal.allowsLoopbackRelays)
        #expect(test.rootPath.hasSuffix("/Kannu/marmot-test"))
        #expect(test.relays == ["ws://127.0.0.1:7777"])
        #expect(test.inboxRelays == test.relays)
        #expect(test.discoveryRelays == test.relays)
        #expect(test.keychainService != normal.keychainService)
        #expect(test.allowsLoopbackRelays)
    }

    @Test func onlyTheDeviceItselfCountsAsThisDevice() {
        #expect(KannuConfiguration.isOnThisDevice("ws://127.0.0.1:7777"))
        #expect(KannuConfiguration.isOnThisDevice("ws://localhost:7777"))
        #expect(!KannuConfiguration.isOnThisDevice("ws://192.168.0.101:7777"))
        #expect(!KannuConfiguration.isOnThisDevice("wss://relay.primal.net"))
    }
}

/// Puts Application Support under a temporary folder, so the test leaves the real one alone.
private final class SupportDirectory: FileManager, @unchecked Sendable {
    private let home: URL

    init(_ home: URL) {
        self.home = home
        super.init()
    }

    override func url(
        for directory: SearchPathDirectory, in domain: SearchPathDomainMask, appropriateFor url: URL?,
        create shouldCreate: Bool
    ) throws -> URL {
        let support = home.appendingPathComponent("Application Support", isDirectory: true)
        try createDirectory(at: support, withIntermediateDirectories: true)
        return support
    }
}
