# Kannu

One private space for a small group: encrypted chat on Marmot, a voice room, screen sharing and a
live map. [docs/design.md](docs/design.md) holds every decision with its source and is read before
any work here: a decision changes there first, then in the code.

## Layout

- `docs/`: `design.md`, the decisions, the order of work and what is still open.
- `apple/`: the Swift and SwiftUI app for Mac and iPhone. Not built yet.
- `android/`: the Kotlin and Compose app. Not built yet.

## Rules

- Native only: "no flutter. native only" (Akira, 2026-12-05). Each platform's app uses that
  platform's own toolkit. No cross-platform UI toolkit, no web view shell.
- Chat, groups and identity come from MDK's MarmotKit, the same version on every platform. Voice
  and screen sharing come from LiveKit's native library of each platform.
- Nothing leaves a device unencrypted for anyone but the group: messages, call keys, call
  signalling and locations all travel inside the Marmot group.
- The app's name is Kannu. The folder, the repository and identifiers are lowercase `kannu`.
