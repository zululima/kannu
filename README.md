<p align="center">
  <img src="src/assets/readme-banner.png" alt="kannu: one private space for a small group, with encrypted chat, a voice room, screen sharing and a live map">
</p>

# Kannu

One private space for a small group: encrypted chat, a voice room, screen sharing and a live map,
on computer and phone. Chat and groups run on [Marmot](https://github.com/marmot-protocol/marmot),
calls go device to device on WebRTC, encrypted end to end.

[src/docs/design.md](src/docs/design.md) has the decisions, the order of work and what the first
round delivers, [src/docs/development.md](src/docs/development.md) what to set up once, and
[src/installing.md](src/installing.md) what installing Kannu puts where and how each part comes
out again.

| Platform | Built with | State |
| --- | --- | --- |
| Mac and iPhone | Swift and SwiftUI | chat, the voice room and screen sharing from the Mac are built; the map is not. Sound went both ways between a Mac and an iPhone; no shared screen has reached another device yet |
| Linux | C++, Qt 6 and QML | not started |
| Windows | not decided | not started |
| Android | Kotlin and Compose | not started |

Linux and Windows matter most, Linux first, then Android and iPhone. The Mac app is for testing.

Code AGPL-3.0-or-later with an [app store exception](LICENSE-APP-STORE-EXCEPTION), the rest
CC BY-SA 4.0. MarmotKit's generated Swift is MDK's, under its
[MIT licence](src/apple/KannuCore/Sources/MarmotKit/LICENSE).
