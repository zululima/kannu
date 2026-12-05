# Design

What Kannu is, what was decided, by whom and from which source. Dates are when the decision was
made. A decision changes here first, then in the code.

## What it is

One private space for a small group: encrypted chat, a voice room people drop into, screen sharing
and a live map of the members. It runs on computer and phone.

Akira's words:

- 2026-12-05: "lets start working on app that runs on computer and phone. should combine white
  noise, mismeet and discord". White Noise is the Marmot messenger, Mismeet is Akira's location
  sharing app.
- 2026-12-05: "small private groups", picked over public communities.
- 2026-12-05: "all three. we have usage. voice is most important. screen sharing is bad on signal
  so that is also should be there".
- 2026-12-05: "no flutter. native only. name is Kannu", then "cant it be kannu with lowercase
  github project namewise". The app is Kannu, the folder and the repository are `kannu`.

## Decisions

| Part | Decision | Source |
| --- | --- | --- |
| Group size | Small private groups, a few dozen members at most | Akira, above |
| Protocol | Marmot (MLS over Nostr) through MDK's app runtime | [1] |
| Toolkits | Each platform's native one, no cross-platform toolkit | Akira, above |
| Mac and iPhone | Swift and SwiftUI, one codebase, MarmotKit for Swift | [2] |
| Android | Kotlin and Compose, MarmotKit for Android | [2] |
| Linux | A native app on Marmot C; toolkit not decided | [3] |
| Windows | No app planned | Claude, 2026-12-05 |
| Voice and screen sharing | LiveKit: its server, self-hosted, and its native client libraries | [4] [5] [6] |
| Call encryption | End to end, with keys the app supplies to LiveKit's key provider | [7] |
| Call keys | Each device makes a random key per call and sends it inside the Marmot group as a custom event; every device makes a new key when a member joins or leaves | Claude, 2026-12-05 |
| Call signalling | "A call started", "joined" and "left" are custom events in the group | [2] |
| Live map | Location updates are custom events in the group, sent after a significant move, as Mismeet sends them | Claude, 2026-12-05 |

Why the call keys travel as custom events: MDK's function that derives extra keys from a group,
`safe_export_secret`, is in its Rust crate `marmot-app` but not in the Swift and Kotlin bindings
(checked at MDK commit 24480770b, 2026-12-05). A custom event is encrypted by the group like any
message, so only current members read it, and it needs no change to MDK or to the Marmot spec.

MarmotKit's README on custom events: they "retain their numeric `kind` and verbatim `plaintext`
content", and they "do not change chat-list activity or notification policy" [2].

## Order of work

1. Mac and iPhone, in Swift.
2. Android, in Kotlin. Akira has no working Android phone, so it is tested in an emulator.
3. Linux, Akira's gaming desktop.

Within a platform: chat first, then voice, then screen sharing, then the map.

## Round one

A Swift app on Akira's Mac and iPhone XR (iOS 18):

- create a group, invite someone and send text;
- a voice room for the group, encrypted end to end;
- screen sharing from the Mac, watched on the iPhone.

The LiveKit server runs on the Mac in this round, reachable on the home network only.

Missing after round one: the live map, the Android app, the Linux app, screen sharing from the
iPhone, ringing and notifications for calls, a call server reachable from outside the home
network, store releases.

## Open

- The toolkit of the Linux app.
- The licence. Mismeet is AGPL-3.0-or-later with an app store exception; MDK is MIT; LiveKit's
  server and client libraries are Apache-2.0.
- Whether the GitHub repository is public or private. None exists yet.
- Who hosts the call server after round one, and how a group names its server.
- Not checked: screen sharing from a Mac with LiveKit's Swift library. LiveKit's docs describe it
  for iPhone.

## Background

- Encrypted Discord-style communities already run on Nostr: Soapbox's Armada on the Concord
  protocol, with LiveKit voice encrypted on each device [8]. Kannu does not compete there.
- MLS suits small groups: every join or leave is a change all members process. The Marmot spec
  sets no member limit, and one invite fits about 1,900 members [9].
- Discord's own calls work the same way as Kannu's: keys from the group, audio encrypted on each
  device, a server that forwards what it cannot read [10].

## Sources

1. https://github.com/marmot-protocol/mdk
2. https://github.com/marmot-protocol/mdk/blob/master/crates/marmot-uniffi/README.md
3. https://github.com/marmot-protocol/mdk/blob/master/crates/marmot-c/README.md
4. https://github.com/livekit/livekit
5. https://github.com/livekit/client-sdk-swift
6. https://github.com/livekit/client-sdk-android
7. https://docs.livekit.io/transport/encryption/start.md
8. https://github.com/soapbox-pub/armada/blob/main/README.md
9. https://github.com/marmot-protocol/marmot/blob/master/transports/nostr.md#nip-44-and-event-size
10. https://discord.com/blog/meet-dave-e2ee-for-audio-video
