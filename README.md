# Kannu

One private space for a small group: encrypted chat, a voice room, screen sharing and a live map,
on computer and phone. Chat and groups run on [Marmot](https://github.com/marmot-protocol/marmot),
calls on [LiveKit](https://github.com/livekit/livekit), encrypted end to end.

Encrypted group chat is built for Mac and iPhone; voice, screen sharing and the map are not.
[docs/design.md](docs/design.md) has the decisions, the order of work and what the first round
delivers, [docs/development.md](docs/development.md) what to set up once.

| Platform | Built with | State |
| --- | --- | --- |
| Mac and iPhone | Swift and SwiftUI | chat is built; the Mac app runs, the iPhone app is not signed yet |
| Android | Kotlin and Compose | second |
| Linux | not decided | third |
