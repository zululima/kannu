# Kannu

One private space for a small group: encrypted chat, a voice room, screen sharing and a live map,
on computer and phone. Chat and groups run on [Marmot](https://github.com/marmot-protocol/marmot),
calls go device to device on WebRTC, encrypted end to end.

Encrypted group chat, a voice room per group and screen sharing from the Mac are built for Mac
and iPhone; the map is not.
[docs/design.md](docs/design.md) has the decisions, the order of work and what the first round
delivers, [docs/development.md](docs/development.md) what to set up once.

| Platform | Built with | State |
| --- | --- | --- |
| Mac and iPhone | Swift and SwiftUI | chat, the voice room and screen sharing from the Mac are built and both apps are installed. The voice room carried sound both ways between the Mac and the iPhone on 2026-12-07; screen sharing is not tried between two devices yet |
| Linux | C++, Qt 6 and QML | not started |
| Windows | not decided | not started |
| Android | Kotlin and Compose | not started |

Linux and Windows matter most, Linux first, then Android and iPhone. The Mac app is for testing.
