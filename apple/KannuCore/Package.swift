// swift-tools-version:6.0
import PackageDescription

// The two binaries, Sources/MarmotKit/MarmotKit.swift and Sources/MarmotKit/PrivacyInfo.xcprivacy
// come from one MarmotKit release. apple/scripts/sync-marmotkit.sh updates them together.
let marmotKitVersion = "0.21.0"
let marmotKitChecksumIOS = "df388b87f57490eaae2b9cbd1d8ffd7fea9a4fe9ae4101ef0f902571ced83668"
let marmotKitChecksumMacOS = "0012fdd749e734169e1aa0bec69a1476544d4900c6e3bf155b005f5fd28afc3d"
let marmotKitRelease = "https://github.com/marmot-protocol/mdk/releases/download/marmotkit-v\(marmotKitVersion)"

let package = Package(
    name: "KannuCore",
    platforms: [
        .iOS(.v18),
        .macOS(.v15),
    ],
    products: [
        .library(name: "KannuCore", targets: ["KannuCore"])
    ],
    targets: [
        .binaryTarget(
            name: "MarmotKitFFI",
            url: "\(marmotKitRelease)/MarmotKitFFI-\(marmotKitVersion).xcframework.zip",
            checksum: marmotKitChecksumIOS
        ),
        .binaryTarget(
            name: "MarmotKitFFIMacOS",
            url: "\(marmotKitRelease)/MarmotKitFFI-macos-\(marmotKitVersion).xcframework.zip",
            checksum: marmotKitChecksumMacOS
        ),
        .target(
            name: "MarmotKit",
            dependencies: [
                .target(name: "MarmotKitFFI", condition: .when(platforms: [.iOS])),
                .target(name: "MarmotKitFFIMacOS", condition: .when(platforms: [.macOS])),
            ],
            resources: [.copy("PrivacyInfo.xcprivacy")],
            // The generated bindings keep file-scope mutable globals that Swift 6 rejects.
            swiftSettings: [.swiftLanguageMode(.v5)],
            linkerSettings: [
                .linkedFramework("Security", .when(platforms: [.macOS])),
                .linkedFramework("SystemConfiguration", .when(platforms: [.macOS])),
            ]
        ),
        .target(name: "KannuCore", dependencies: ["MarmotKit"]),
        .testTarget(name: "KannuCoreTests", dependencies: ["KannuCore"]),
    ]
)
