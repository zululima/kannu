# Kannu

One private space for a small group: encrypted chat, a voice room, screen sharing and a live map,
on computer and phone. Chat and groups run on [Marmot](https://github.com/marmot-protocol/marmot),
calls go device to device on WebRTC, encrypted end to end.

Encrypted group chat and a voice room per group are built for Mac and iPhone; screen sharing and
the map are not.
[docs/design.md](docs/design.md) has the decisions, the order of work and what the first round
delivers, [docs/development.md](docs/development.md) what to set up once.

| Platform | Built with | State |
| --- | --- | --- |
| Mac and iPhone | Swift and SwiftUI | chat and the voice room are built; chat and the voice room are built; both apps are installed, no sound tested yet. The voice room passes its tests and has not carried sound between two devices yet |
| Android | Kotlin and Compose | second |
| Linux | not decided | third |
