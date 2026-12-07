import Foundation
import Testing

@testable import KannuCore

@Suite struct ConfigurationTests {
    /// An iPhone app's data lives under /var, which is a link on the Mac too.
    @Test func aStorageRootHasNoLinkInItsPath() {
        let viaLink = URL(fileURLWithPath: "/var/tmp")
        #expect(KannuConfiguration.canonicalPath(of: viaLink) == "/private/var/tmp")
    }
}
