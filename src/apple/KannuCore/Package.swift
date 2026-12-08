// swift-tools-version:6.0
import PackageDescription

// The two binaries, Sources/MarmotKit/MarmotKit.swift, Sources/MarmotKit/PrivacyInfo.xcprivacy
// and MDK's MIT licence in Sources/MarmotKit/LICENSE come from one MarmotKit release.
// src/apple/scripts/sync-marmotkit.sh updates them together.
let marmotKitVersion = "0.21.0"
let marmotKitChecksumIOS = "df388b87f57490eaae2b9cbd1d8ffd7fea9a4fe9ae4101ef0f902571ced83668"
let marmotKitChecksumMacOS = "0012fdd749e734169e1aa0bec69a1476544d4900c6e3bf155b005f5fd28afc3d"
let marmotKitRelease = "https://github.com/marmot-protocol/mdk/releases/download/marmotkit-v\(marmotKitVersion)"

// WebRTC as livekit/webrtc-xcframework builds it: one dynamic framework for iPhone and Mac, its
// classes prefixed LKRTC. src/docs/design.md says why this build; only Calls/WebRTCCallEngine.swift
// imports it.
let webRTCVersion = "150.7871.10"
let webRTCChecksum = "8a521ec9ce843b143310c92260077717d3ddb4df82c21f3d99da92c455b7dd60"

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
        .binaryTarget(
            name: "LiveKitWebRTC",
            url: "https://github.com/livekit/webrtc-xcframework/releases/download/\(webRTCVersion)/LiveKitWebRTC.xcframework.zip",
            checksum: webRTCChecksum
        ),
        .target(
            name: "MarmotKit",
            dependencies: [
                .target(name: "MarmotKitFFI", condition: .when(platforms: [.iOS])),
                .target(name: "MarmotKitFFIMacOS", condition: .when(platforms: [.macOS])),
            ],
            exclude: ["LICENSE"],
            resources: [.copy("PrivacyInfo.xcprivacy")],
            // The generated bindings keep file-scope mutable globals that Swift 6 rejects.
            swiftSettings: [.swiftLanguageMode(.v5)],
            linkerSettings: [
                .linkedFramework("Security", .when(platforms: [.macOS])),
                .linkedFramework("SystemConfiguration", .when(platforms: [.macOS])),
            ]
        ),
        .target(name: "KannuCore", dependencies: ["MarmotKit", "LiveKitWebRTC"]),
        .testTarget(name: "KannuCoreTests", dependencies: ["KannuCore"]),
    ]
)
