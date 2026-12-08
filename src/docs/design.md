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
| Linux | A native app in C++ on Qt 6 with QML, on Marmot C. Akira, 2026-12-08: "i assume qt since ill be using kde", when asked to pick between Qt 6 with QML and GTK 4 | Akira, [3] |
| Windows | A native app, toolkit not decided. Akira, 2026-12-08: "windows native app is also crucial because we play there cs2". Until then no app was planned (Claude, 2026-12-05) | Akira |
| Voice and screen sharing | WebRTC, device to device: each device in a call connects directly to every other one, with no call server (Akira, 2026-12-05: "livekit server? cant we do that serverless?", then "Yes, go serverless") | [4] [5] [6] |
| Call encryption | WebRTC's own encryption of each direct link. The two devices exchange the link's certificate fingerprints inside the Marmot group, so only a member can be at the other end | Claude, 2026-12-05 |
| Call size | About 4 to 6 people: every device uploads to every other one, and a screen share is encoded once per viewer | Claude's judgement, 2026-12-05, not measured |
| Call setup | An offer and an answer per pair of devices are custom events in the group, each a complete session description with its network candidates and its certificate fingerprint. [The voice room](#the-voice-room) has the events and the rules | Claude, 2026-12-05 |
| Call signalling | Joining and leaving a group's voice room are custom events in the group. Nothing announces a call and nothing rings | Claude, 2026-12-05 |
| Live map | Location updates are custom events in the group, sent after a significant move, as Mismeet sends them | Claude, 2026-12-05 |
| Repository | Public, on GitHub under Akira's own account | Akira, 2026-12-08: "Public now", after asking "why private?" |
| Licence | The code AGPL-3.0-or-later with an app store exception, in `LICENSE` and `LICENSE-APP-STORE-EXCEPTION`, both as Mismeet has them; the rest, such as the docs and the pictures, CC BY-SA 4.0 in `LICENSE-PROSE`. MDK is MIT, and MarmotKit's generated Swift keeps MDK's licence beside it. The repository of the WebRTC build for Apple platforms is MIT [5], and the framework in it carries WebRTC's own licence, BSD with three clauses (the `LICENSE` file inside the framework archive); the Android build's licence [6] is not checked. White Noise's Mac and iPhone apps are AGPL-3.0; Kannu holds no code of theirs | Akira's licence for their own repositories, with the public repository of 2026-12-08 |

Why call setup travels as custom events and no key is derived from the group: MDK's function that derives extra keys from a group,
`safe_export_secret`, is in its Rust crate `marmot-app` but not in the Swift and Kotlin bindings
(checked at MDK commit 24480770b, 2026-12-05, and in the Swift bindings of MarmotKit 0.21.0, the
release the app uses, the same day). A custom event is encrypted by the group like any message, so
only current members read it, and it needs no change to MDK or to the Marmot spec.

MarmotKit's README on custom events: they "retain their numeric `kind` and verbatim `plaintext`
content", and they "do not change chat-list activity or notification policy", apart from a
kind-1111 thread message [2]. Two things follow for the later slices (Claude, 2026-12-05):

- A custom event is a row in the conversation like a message, so the chat view draws only the
  kinds it knows, kind 9 text and the group's own notices, and skips the rest.
- Sent through the app's client, an event of kind 4242 reached the other member's event stream
  over public relays in the relay test. The voice room's events travel the same way since the
  second slice. No location update has been sent yet.

## The Mac and iPhone app

Decided while building chat, the first slice. All rows: Claude, 2026-12-05.

| Part | Decision | Why |
| --- | --- | --- |
| Systems | iOS 18.0 and macOS 15.0, the Mac on Apple silicon only | MarmotKit's minimums, and its Mac binary has no Intel slice [11] |
| Bundle identifiers | `app.kannu.ios` and `app.kannu.mac`, two targets built from one set of sources | The identifiers a signing team registers stay apart per platform |
| Project | XcodeGen spec `src/apple/project.yml`, Swift 6, as in Mismeet | The project file is generated, so it is never merged by hand |
| MarmotKit | Release 0.21.0, pinned by checksum: its binary for each platform, its generated Swift and its privacy manifest, in the local package `KannuCore` | The way its distribution guide gives for a Swift package [11] |
| Where MarmotKit is used | One object, `KannuClient`, behind the protocol `ChatService`. Views and view models never import MarmotKit | View models are tested against a fake, with no relay and no keychain |
| Group events | One stream in, `groupEvents()`, and one call out, `sendGroupEvent`, both on `ChatService` | The voice room's events and location updates travel this way |
| Storage | MarmotKit's databases under `Application Support/Kannu/marmot`, kept out of backups. The app keeps no store of its own | A second store drifts from the first. The database keys stay on the device, so a restored copy could not be read |
| Account keys | In the system keychain, through MarmotKit, under the service `app.kannu` | MarmotKit's default on both platforms [2] |
| Services | MarmotKit's neutral settings: none of White Noise's media, picture, ranking or recovery services. A new group is text only until Kannu names a media server | Nothing falls back to another project's servers [2] |
| What others can see | No client name on the published KeyPackage, and no fetching of profile pictures or attachments | A client name tells every relay which app a key uses; a fetch tells a server who looks at whom |
| New account | A new key gets MarmotKit's generated name. Until its relay lists and KeyPackage are published, the chat list and the key sheet say that it cannot be invited yet | Before that nobody can invite it [2] |
| Signing in with a key | MarmotKit's step by step sign-in. The key's published relay lists change only through a repair the person approves, the person is told when the key may be in use on another device, and a cancelled sign-in leaves no account and no key behind | An existing key may already have relay lists and other devices that a blind publish would overwrite [2] |
| Chat list and chat view | MarmotKit's live windows: 100 chats, and the latest 200 messages of a chat | No paging is built yet |
| Sending | MarmotKit's durable local send: the message shows at once and is marked sent or failed afterwards | A message typed offline is not lost [2] |
| Texts | English, in a string catalog, with the sentences written in the views | Finnish is added as a second language of the same catalog |

### Relays

A new account names `wss://relay.primal.net` as its only relay, for its relay list and for its
inbox, where invitations arrive. Signing in with an existing key also looks for that key's lists on
`wss://relay.damus.io`, `wss://nos.lol` and `wss://purplepag.es` (Claude, 2026-12-05).

Why one relay: of 12 public relays tried on 2026-12-05, two carried the whole flow, and the other
of the two is White Noise's own. Each relay was tried alone with the relay test: two new accounts
in one process on one home connection, a group, an invitation by npub, a text each way.

| Relay | What happened |
| --- | --- |
| `relay.primal.net` | Passed, in 4 to 6 seconds |
| `relay.eu.whitenoise.chat` | Passed, in 9 seconds |
| `relay.damus.io` | Answered the connection with HTTP 503; the account was never published |
| `nos.lol`, tried twice | Accounts published; the invited account was reported as not added and no invitation arrived |
| `nostr.mom` | As `nos.lol` |
| `offchain.pub` | As `nos.lol` |
| `relay.snort.social` | As `nos.lol`, though the relay held the inviter's relay lists and KeyPackage |
| `relay.nostr.net` | Held the relay lists and KeyPackage; the invitation never arrived |
| `nostr.bitcoiner.social` | The invitation was reported sent and never arrived |
| `relay.ditto.pub` | The account was not published within 60 seconds |
| `relay.0xchat.com` | As `relay.ditto.pub` |
| `nostr.oxtr.dev` | As `relay.ditto.pub` |

Why the ten failed is not checked. A guess: a relay refuses or does not hand out one of the event
kinds Marmot needs, the KeyPackage (30443), the wrapped invitation (1059) or the group message
(445). Reading each relay's answers to a publish and to a subscription would settle it.

White Noise's relays are run by the Internet Privacy Foundation, and their information document
calls them "not a general-purpose Nostr relay", so Kannu does not use them unasked.

## The voice room

Built for Mac and iPhone as the second slice. Every rule and row in this section: Claude,
2026-12-05, on Akira's decision of the same day that calls run device to device with no call
server. Android and Linux implement the same events and rules.

A group has one voice room. A device that joins it opens one direct WebRTC link to every other
device in it and sends its microphone over each. A device is in one room at a time.

### Events

Each event is a custom Marmot event in the group, sent with MarmotKit's `sendCustomEvent`: no
tags, and a JSON object as its content. The group encrypts it like a message, so every member's
device reads it, in the room or not, and nobody else does.

| Kind | Name | Sent | Fields |
| --- | --- | --- | --- |
| 4810 | join | once, when the device has entered the room | `v`, `session` |
| 4811 | leave | when the device leaves the room | `v`, `session` |
| 4812 | offer | to open a link to one device | `v`, `session`, `to`, `link`, `sdp` |
| 4813 | answer | once, by the device an offer names | `v`, `session`, `to`, `link`, `sdp` |

| Field | Value |
| --- | --- |
| `v` | 1. A device ignores an event with any other value |
| `session` | The sending device's name for this stay in the room: 16 lowercase hex digits from 8 random bytes, new at every join |
| `to` | The device the event is for: `{"account": "<its account's public key in hex>", "session": "<its session>"}` |
| `link` | The link's name: 16 lowercase hex digits, picked by the offering device. The answer repeats it |
| `sdp` | The WebRTC session description, complete: the device first waits for its network candidates, 2 seconds at most, so no candidate travels as an event of its own. 32768 bytes at most |

A join reads `{"session":"3f9a02c41be07d55","v":1}`.

The kinds are four numbers MarmotKit keeps for nothing of its own: `sendCustomEvent` refuses a
kind it reserves, and the relay test sent all four. The table of kinds in the Nostr NIPs
repository lists none of them [14]. The events carry no tags, so nothing in them can pass for a
mention.

### Rules

A device in a room is the pair of its account and its session. The account is the event's sender
as MarmotKit reports it. The session is the device's own claim.

What a device ignores:

- an event it cannot parse, and an event of its own account under a session it used itself;
- an event whose sender is not a member of the group now. The device asks MarmotKit for the
  members when it joins, again when a sender is not among them, and again at every change of the
  group, when it closes its links to accounts that are members no longer. Removed itself, it ends
  its call;
- a join, an offer or an answer whose sender's timestamp is more than 60 seconds from its own
  clock, earlier or later. A device that comes online hours later starts nothing from what it
  missed, and two devices whose clocks differ by more than that cannot call each other;
- a join, an offer or an answer of a session whose leave it has already received, since relays
  keep no order.

What a device in the room does:

- Any other event of a device shows that the device is in the room. A device with no link to it
  opens one and sends an offer. So of two devices, the one already in the room offers to the one
  whose join it receives, and a join lost on the way is made up for by that device's next event.
- It answers an offer that names it in `to`, and no other.
- Two devices that join at the same moment both offer. Then the offer of the lower device stands:
  the higher one closes its own link and answers. Lower is the smaller account, compared as the
  bytes of its hex, and between two devices of one account the smaller session.
- An offer with a new `link` from a device replaces the link to it, unless the receiver's own
  offer to that device stands by the rule before: still unanswered, not failed, and the receiver
  the lower of the two.
- It takes an answer only from the device its offer named, carrying that offer's `link`, and only
  while the offer is unanswered.
- At a leave it closes the link to that device.
- A link that has not connected 30 seconds after it was opened has failed, and so has one WebRTC
  gives up on. A failed link is shown and not tried again. Leaving and joining anew, as a new
  session, makes every device offer again.

One account in the room on two devices is two devices like any other two: they link to each
other and to everyone else, and each shows the other as its own account on another device.

A device outside the room keeps the same record of who joined and left, for the events that
arrive while the app runs. It is a hint: a device that dropped out without a leave stays on it.

A join costs one event, then an offer and an answer for each device already in the room. A leave
costs one.

Each link carries one audio stream each way, and since 2026-12-08 a video section for a screen,
see [Screen sharing](#screen-sharing). Mute stops the sound, not the link: the device sends
silence and keeps its microphone open.

### What is authenticated

- The account behind every event. MarmotKit reports the sender from the MLS credential that
  OpenMLS verified for the message (`member_id_of_processed_message` in
  `crates/cgka-engine/src/identity.rs` at the 0.21.0 tag), and the device checks that account
  against the group's members.
- The certificate at the other end of a link. A session description carries the fingerprint of
  the certificate its device made for the link, and WebRTC completes a link only with the holder
  of that certificate's key. The description arrives in an authenticated event, so a link ends at
  a device that holds a member's key, and the room lists that member for it. Tested: with one
  digit of the fingerprint changed, in the answer or in the offer, the deceived device's link
  fails and neither device receives audio.
- So nobody outside the group can open, read or alter a link, a relay included, and no member
  can pose as another or listen without being listed.

What is not authenticated:

- Which device of an account sent an event. MarmotKit names the account only: its received
  message has a `sender` and no device, and its README lists members as accounts with a count of
  devices [2]. Any device that holds the account's key in the group can join as that account,
  under any session.
- The timestamp. It is the sender's own clock, so a member can make an old event of theirs look
  fresh, which gains them nothing a new event would not.
- Who is in the room, for a device outside it: the hint above.

What every member of the group learns, in the room or not: who joins and leaves and when, and the
network addresses in each description, which are the device's addresses on its own network and,
through the STUN server, the address its router shows the internet.

Not checked: whether MarmotKit compares the public key written inside an event with the MLS
sender; which DTLS version and ciphers the WebRTC build negotiates; what a relay can tell a
call's events from a chat's by, such as their size and timing.

### The Mac and iPhone build

| Part | Decision | Why |
| --- | --- | --- |
| WebRTC build | `livekit/webrtc-xcframework` 150.7871.10 [5], a binary target of `KannuCore` pinned by the checksum of its archive | See below |
| Where WebRTC is used | One file, `Calls/WebRTCCallEngine.swift`, behind the protocol `CallEngine`. The room's rules are in `VoiceRoomModel` | The rules are tested against a fake engine, and another WebRTC build replaces one file |
| Candidates | Only UDP. A description goes out when candidate gathering is done, or after 2 seconds with those found | One offer and one answer per pair. Where the STUN server does not answer, a description probably waits the whole 2 seconds: not measured |
| STUN server | `stun:stun.cloudflare.com:3478`, in `KannuConfiguration.defaultStunServers` | Two devices behind different routers can try to reach each other. Open, see below |
| Session | A new random one at every join, never stored | MarmotKit names no device, and an event for an earlier stay in the room finds nobody |
| Where the room lives | One `VoiceRoomModel` for the account, beside the chat list | A call goes on while another chat is open, and on the iPhone while the chat list is |
| Microphone | Asked for at the first join. Refused, the device does not join and says why | Nobody sits in a room unheard without knowing |
| iPhone audio | Play and record, voice chat mode, the speaker unless a headset is connected, Bluetooth hands-free allowed. Background mode `audio`, so a call goes on with the screen locked | Claude's judgement: a room people drop into is used hands-free. Not run on an iPhone |
| Mac sandbox | Entitlements for audio input and, beside outgoing connections, for incoming ones | A link receives the other device's packets on a port it opened, and the sandbox profile allows packets in only with `network.server` (`network-server` in `/System/Library/Sandbox/Profiles/appsandbox-common.sb`). Not checked on a signed build whether a link connects without it |
| Local network | A usage text for the local network on both platforms | Two devices at home link over the local network, which the iPhone lets an app use only after asking. From Apple's documentation of `NSLocalNetworkUsageDescription` as remembered, not read today |
| Permission texts | In `InfoPlist.xcstrings`, with the same English in `project.yml` | Finnish is added to the catalog like every other text |

Why LiveKit's build of WebRTC and not `stasel/WebRTC` [12], both read on 2026-12-05:

| | `livekit/webrtc-xcframework` | `stasel/WebRTC` |
| --- | --- | --- |
| Newest release | 150.7871.10 of 2026-12-04, one a week before it | 158.0.0 of 2026-11-18, two in the month before it |
| Source | `webrtc-sdk/webrtc`, WebRTC with LiveKit's changes | Google's WebRTC, by its README with no changes |
| Licence | Repository MIT, the framework WebRTC's BSD | Build scripts BSD, the framework WebRTC's BSD |
| Platforms | iOS 13, macOS 10.15, device and simulator, Apple silicon and Intel | iOS 15, macOS 12, the same slices |
| Download | 687 MB, most of it debug symbols for eight platforms. The Mac framework is 29 MB, the iPhone one 12 MB | 46 MB |

LiveKit's was chosen for its audio. Its audio module runs on AVAudioEngine and has a mode with
no audio device at all, `setManualRenderingMode`, so the tests here send real audio packets
between two engines without touching the microphone. The same fork is published for Android [6],
so both platforms can run one WebRTC. Against it: the download, which SwiftPM and Xcode each
fetch and unpack to 2.1 GB, more code than Google's own in the call path, and class names with
the prefix `LKRTC`. Not tried: `stasel/WebRTC` itself, whose factory takes an audio device an app
writes.

What the STUN server learns: the address and port a device's router shows the internet, each time
the device opens a link, and so when it joins a room and about how many devices are there.
Nothing of the group, the accounts or the call. That is how WebRTC gathers candidates as Claude
knows it; the tests ask no STUN server, so it is not measured. Cloudflare's documentation lists
the address among its service addresses [13]. The page prices the relay beside it and states no
price and no terms for STUN alone. Not checked: whether an app may use it without a Cloudflare
account.

### What the tests showed

On 2026-12-05, on the Mac. The engines in every test ran without an audio device and offered
loopback addresses only.

- Two engines in one process linked, and each had sent and received 21 audio packets, 0.6
  seconds after the test began. The offer was 1341 bytes with 2 candidates, the answer about
  1300. The Mac's default microphone was not running before or during, by CoreAudio's
  `kAudioDevicePropertyDeviceIsRunningSomewhere`. The same test passes on the iPhone simulator.
- Three devices that joined in the same moment, each with the room's model over a real engine and
  the group a table in memory, all linked to both others, six runs out of six.
- Over `relay.primal.net`, two new accounts in one process: Bob's device saw Alice join, both
  devices reported the link connected within a second of Bob's join, audio packets arrived at
  both, and Alice's device dropped the link when Bob left. The whole test took 9.5 seconds.
  MarmotKit did not hand a device its own join back.

On 2026-12-07, between the signed Mac app in its sandbox and the app on the iPhone XR, each on
its own account, in a group the Mac created and invited the iPhone to:

- With the Mac in the room, the iPhone joined. The Mac got the join and sent its offer within a
  second, the iPhone answered in the same second, and both reported the link connected two
  seconds after the join, by the debug log of both apps.
- Akira spoke into each device and heard it on the other: "Yes, both ways".
- Before that, in the first run of the iPhone app after it accepted the invitation, nothing the
  iPhone sent in the room reached the Mac, while the iPhone showed the Mac in the room. Both
  apps were then reinstalled with the debug log, which restarted them, and the next join
  linked. The cause is open, see [Open](#open).
- Three tries to make that happen again, none did. The iPhone app was installed afresh, its key
  made with its button, the Mac invited it to a new group and the iPhone joined the room right
  after accepting: the Mac got the join in the same second, and the link connected a second
  after the Mac joined. A simulator's new account sent a chat message right after accepting an
  invitation, once to the first group the Mac app created in a run and once to the second: both
  arrived at once.
- Over `relay.primal.net`, MarmotKit answered `published` to every voice room event of the
  relay test, each on the one relay, and the group stayed at epoch 1 from the invitation to
  the leave.

On 2026-12-08, between the same two apps in the group "Hunt", from 17:20 to 17:32, no link formed:

- MarmotKit answered every join, offer and leave of both devices with `completionUnknown,
  published 0`, 13 to 14 seconds after the event's timestamp. The day before it answered
  `published`.
- The events still arrived, 39 to 43 seconds after their timestamp, where they took under a
  second the day before. One leave arrived after 176 seconds.
- The iPhone's join reached the Mac 41 seconds old, inside the 60 seconds, so the Mac opened a
  link and sent its offer. The offer reached the iPhone 43 seconds old, 13 seconds after the
  Mac's link had failed at its 30 seconds. With the rules as they are, a relay that delivers
  after 40 seconds lets no link form.
- Between 17:32 and 17:36 the relay answered a plain read, a `REQ`, in 0.24 seconds, while the
  relay test's new account failed twice with "publish failed: send event timed out" after 13
  seconds. The same test published its account to `nos.lol` in those minutes. The Mac was on
  the home network with no VPN.

Not checked: whether `relay.primal.net` took events that slowly from everyone or only from this
address, which the relay tests of the same day had sent new accounts from, and which network
the iPhone was on.

Not tested: the STUN server, two devices on different networks, a phone on mobile data, more
than two devices with sound, and a call while the iPhone app is in the background. Not checked:
which network each device was on in the test of 2026-12-07, and which addresses the link used.

### Not built

- A second try for a failed link, and a new path when a device changes network. The person
  leaves and joins again.
- A leave when the app quits or loses its network: the others see the link fail.
- Ringing, notifications and CallKit.
- Who is speaking, who is muted, and a choice of microphone and speaker.
- The relay for pairs of networks that cannot connect directly.

## Screen sharing

Built for Mac and iPhone on 2026-12-08: the Mac shares, both show a shared screen. Not tried
between two devices yet. Every rule and row in this section: Claude, 2026-12-08. Android,
Windows and Linux implement the same rules.

A device in a voice room can show its screen to the other devices there. The pictures travel on
the room's links, so they are encrypted and authenticated as the sound is. No event announces a
share, and a device outside the room does not learn of one.

### On a link

- Every offer has one video section beside its audio section, open in both directions, from the
  start. A device that shares nothing sends nothing on it. The answer keeps the section open
  both ways.
- To share, a device puts its screen's video track on that section of every link it has, and of
  every link it opens or answers while it shares. To stop, it takes the track off. Neither needs
  a new offer or answer.
- While it shares, a device sends at least one picture a second, also of a screen that stands
  still.
- A device takes a link's screen as on from the first picture that arrives on the link, and as
  off when none has arrived for 3 seconds or the link closes.
- A link whose offer has no video section carries no screen. No build has been released, so no
  such offer exists outside this repository's history.
- The video codec is the one the two devices' WebRTC agrees on.
- Any number of devices in a room can share at once. Which screen a device shows is its own
  choice.

Why pictures and no event say that a share is on: a device that joins a room later, or whose
link opens late, sees the share from its first picture, with nothing told again, and a share
leaves nothing in the members' message databases, where every custom event is kept, see
[Open](#open). The cost: a share's end shows up to 3 seconds late, and a device outside the room
cannot show that someone shares.

A device that shares encodes its screen once for every device it has a link to, as
[Decisions](#decisions) says of the call's size.

### The Mac and iPhone build

| Part | Decision | Why |
| --- | --- | --- |
| Who shares | The Mac. The iPhone watches only | Round one. Sharing an iPhone's screen is not built |
| What is shared | What the person picks in the system's own picker, `SCContentSharingPicker`: a display, an app or a window | Kannu never lists other apps' windows itself, and macOS shows in the menu bar that the screen is shared. Not checked: whether macOS also asks for the Screen Recording permission |
| Capture | ScreenCaptureKit, at most 30 pictures a second, the longer side at most 1920 pixels, the pointer shown | Claude's judgement, not measured |
| Still screen | ScreenCaptureKit sends no picture while nothing on the screen changes, so the app sends the last one again: every 100 milliseconds for 3 seconds after the newest picture, then every second | The rule above, and the first test below |
| Sending | At most 30 pictures a second, and every link, with a screen on it or not, starts from an assumed 1.5 Mbit/s where WebRTC's own start is 300 kbit/s | The first test below |
| Codec | H.264 offered first, VP8 second, each with the entries that resend and protect its packets. VP9, AV1 and H.265 are left out | Both devices encode and decode H.264 in hardware. VP8 is for a platform whose WebRTC has no H.264. Fewer codecs keep the session description small |
| What the picker allows | One display, one app or one window. Changing the content from the menu bar while sharing is switched off | The running capture is not moved to new content |
| Drawing | The call engine hands the decoded pictures on as pixel buffers, and a view of the app draws them with `AVSampleBufferDisplayLayer` | WebRTC stays in the one file that imports it |
| Which screen | The first sharing device in the room's list | Choosing between two shares is not built |
| iPhone | The app also turns to landscape, a tap on the screen fills the display with it, and the phone stays awake while it shows a screen | A Mac's screen is wide, and a watcher does not touch the phone |
| Tests | A source of generated pictures stands in for the screen | A test never captures the screen and never brings up the picker |

Not built: sharing from the iPhone, the sound of what is shared, choosing between two shares,
zooming into a screen, and a choice of sharpness against smoothness. A link that is replaced
while its screen is shown may stay black until the list of sharing devices changes.

### What the tests showed

On 2026-12-08, on the Mac, between two engines in one process that offered loopback addresses
only. Generated pictures stood in for the screen.

- With WebRTC's defaults and one still picture resent every second, 1 of 9 pictures arrived at
  the other engine, so its screen would have gone off after 3 seconds. With the three changes
  the table gives under Still screen and Sending, one picture of 1920 by 1080 pixels kept the
  other engine's screen on for 9 seconds. Why the others were dropped is not checked.
- A share started and stopped on a linked pair with no new offer or answer, and pictures of
  640 by 360 pixels arrived at that size. A link offered or answered while its device shared
  carried the pictures too.
- An offer with the video section is 3528 bytes and an answer 3366, where they were 1339 and
  1302 with sound alone. Over `relay.primal.net` the relay test passed with them, as events of
  3907 and 3739 bytes.
- A source that ended by itself ended the share, and an offer with no video section left its
  link without a screen.

On 2026-12-08, in the signed Mac app in its sandbox, in the room of the test the voice room's
section gives for that day:

- The share button brought up the system's picker. Akira picked, and the capture started 60
  milliseconds after Kannu asked for it, by the system log, so macOS put no permission question
  in between.
- No link formed in that test, so no picture left the Mac.

Not tested: whether the capture hands out pictures, a share stopped from the menu bar, the
drawing of a screen in the app, the tap that fills the iPhone's display, landscape, the iPhone
staying awake, VP8, and an iPhone XR decoding a Mac's screen. The tests were not run on the
iPhone simulator.

## The Linux app

Not started. What follows is Claude's plan of 2026-12-08, written on the Mac, so nothing in it
has run on Linux. It is built and tested on Akira's CachyOS desktop, which runs KDE Plasma.

| Part | Plan | Checked |
| --- | --- | --- |
| Toolkit | Qt 6, the views in QML, the rest in C++ | Akira's pick, see [Decisions](#decisions) |
| Folder | `src/linux/`, built with CMake: a library with everything that is not a view, and the app with the QML views, as `KannuCore` and `Kannu` are on the Mac | |
| Marmot | Marmot C from the MDK release the Apple app's MarmotKit comes from, linked as `libmarmot_c`. One class talks to it, behind an interface, as `KannuClient` does behind `ChatService` | A build for Linux on x86_64 is in each release [15]. Not checked: that it has every call Kannu makes |
| WebRTC | Google's WebRTC as LiveKit builds it for Linux, the build the Apple app uses for Mac and iPhone. One class uses it, behind an interface, as `WebRTCCallEngine` does behind `CallEngine` | `webrtc-linux-x64-release.zip`, 156 MB, is in LiveKit's release `webrtc-a6e4448` of 2026-12-02, beside builds for Windows and Android [16]. Not checked: which WebRTC version it holds against the Apple app's 150.7871.10, what the archive contains, and whether it links into a Qt app |
| Sound | The microphone and the speakers through WebRTC's own audio device code | Not checked: that it works with PipeWire, which sound server the desktop runs |
| Screen capture | The desktop portal's screen cast, which shows the system's own picker and hands over a PipeWire stream, so Kannu lists no windows itself, as on the Mac | Not checked on the desktop |
| Keys | The desktop's keyring, never a file of Kannu's own | Not checked: which library, and what Marmot C stores by itself |
| Texts | Written in the QML views and marked for translation there. The library returns typed values, never sentences | |
| Tests | Of the library alone: no window, no keyring, no microphone, no picker and no network, as on the Mac. The relay tests run only when asked for | |

The order within the app is the one for every platform: chat first, then the voice room, then
screen sharing, then the map. The first step before any view: a test in which two accounts made
through Marmot C chat in a group over the relay, as `RelayIntegrationTests` does on the Mac, and
one in which an account made by the Linux library chats with the Mac app.

The voice room and screen sharing follow the rules in [The voice room](#the-voice-room) and
[Screen sharing](#screen-sharing). Where a rule there turns out to say too little for a second
implementation, the rule is made clearer there first.

## Order of work

Akira, 2026-12-08: "linux and windows are the biggest ones, then android and ios. no need for mac
app but since were building it here too why not for testing purposes".

1. Linux and Windows, the platforms the group uses most. Linux is built first: Akira,
   2026-12-08, "Linux first", when asked which. MDK's releases hold a library built for Linux
   and none for Windows, see [Open](#open).
2. Android and iPhone. Akira has no working Android phone, so Android is tested in an emulator.

The Mac app is for testing: every part is built and tried there first, beside the iPhone app
that shares its code, and nobody needs it for itself. Chat and the voice room were built for Mac
and iPhone under the order of 2026-12-05, which put them first, then Android, then Linux, and
planned no Windows app.

Within a platform: chat first, then voice, then screen sharing, then the map.

## Round one

A Swift app on Akira's Mac and iPhone XR (iOS 18):

- create a group, invite someone and send text;
- a voice room for the group, encrypted end to end;
- screen sharing from the Mac, watched on the iPhone.

Calls run on the home network in this round, where devices reach each other directly.

Missing after round one: the live map, the Android app, the Windows app, the Linux app, screen
sharing from the iPhone, ringing and notifications for calls, a relay for network pairs that
cannot connect directly, store releases, and what [The voice room](#the-voice-room) and
[Screen sharing](#screen-sharing) list as not built.

## Open

- Which relays Kannu uses. One relay run by one company carries every invitation today. The
  choices: a relay of Kannu's own, White Noise's relays if the Internet
  Privacy Foundation agrees, or Primal's alone. On 2026-12-08 that one relay took events so
  slowly that the voice room could not link two devices, see
  [What the tests showed](#what-the-tests-showed).
- Where pictures and files go. With no media server named, a new group is text only [2].
- Whether the voice room's events and location updates should stay in each member's message
  database, where MarmotKit stores a custom event like a message. Every join leaves a join there,
  and an offer and an answer of about 1.3 kB each for every device already in the room. Not
  checked: how to keep one out or remove it.
- Which STUN server the apps ask, Akira's call. The default is Cloudflare's, see
  [The voice room](#the-voice-room). The choices: a. Cloudflare's; b. Google's
  `stun.l.google.com:19302`, which most WebRTC examples use and for which no documentation page
  was looked for; c. none, so calls connect only where the devices' own addresses reach each
  other, as on one home network; d. a server of Kannu's own, together with the relay below.
- Why nothing the iPhone sent in the voice room reached the Mac in the iPhone app's first run
  after it accepted the invitation, on 2026-12-07. It did not happen again in three tries the
  same day, see [What the tests showed](#what-the-tests-showed). Ruled out: the relay, which
  carried the relay tests in the same minutes; the Mac app's receiving side, which showed a chat
  message from a simulator's account sent right after that account accepted an invitation; an
  account new to the group, since one made with the iPhone app's button joined at once and
  linked; and a group that is not the first the Mac app created in a run. Not tested again:
  an account made by a test run that quit the app the moment the account existed, as the
  iPhone's was that time. A guess no log shows: MarmotKit held the iPhone's events back.
  `sendCustomEvent` answers `published`, `acceptedPending` or `completionUnknown`, and Kannu
  takes all three for sent. The debug log now keeps that answer for every event, and each
  group's joins, epoch changes and faults as MarmotKit reports them, so the next time both
  logs are read first.
- What the room does when MarmotKit answers a join, an offer or an answer with
  `acceptedPending` or `completionUnknown`. Today it shows the device in the room as if the
  event went out. On 2026-12-08 every event answered `completionUnknown` arrived, 39 to 43
  seconds after its timestamp and once after 176. Not checked: what `acceptedPending` leads
  to. Also open: whether the 30 seconds of a link should run from the offer's arrival, or be
  longer, so that a slow relay delays a link without failing it.
- Not checked: whether the Mac asks for the local network as the iPhone does.
- Whether Linux and Windows share code under their own toolkits.
- The Windows app: its toolkit, and which machine it is built and tested on. MDK's releases
  0.21.0 to 0.23.0-rc.1 hold nothing built for Windows: MarmotKit is for Swift and Kotlin, and
  Marmot C is one archive for Linux on x86_64, with `libmarmot_c.so`, `libmarmot_c.a` and
  `marmot.h` (read on 2026-12-08) [15]. Marmot C is a C interface over the same runtime as
  MarmotKit, by its guide [3]. Not checked: whether MDK builds for Windows from its source,
  and whether Marmot C has every call Kannu makes. The group plays Counter-Strike 2 on
  Windows (Akira, 2026-12-08), so sharing a game's picture from there is a use to design for:
  30 pictures a second and 1920 pixels are Claude's guess for a Mac's desktop, not for a game.
- Which relay serves network pairs that cannot connect directly, such as a phone on mobile data
  [4], and how a group names it. Not checked: whether Akira's iPhone on mobile data reaches the
  Mac directly.
- Not checked on a device: screen capture on the Mac feeding a WebRTC video track. The code is
  written, see [Screen sharing](#screen-sharing).

## Background

- Encrypted Discord-style communities already run on Nostr: Soapbox's Armada on the Concord
  protocol, with LiveKit voice encrypted on each device [8]. Kannu does not compete there.
  Armada also makes peer-to-peer calls over iroh, a library for direct links with public
  fallback relays [8] [7]. For Kannu it is a candidate for the fallback relay, not the call
  engine: it carries data only.
- MLS suits small groups: every join or leave is a change all members process. The Marmot spec
  sets no member limit, and one invite fits about 1,900 members [9].
- Discord's own calls work the same way as Kannu's: keys from the group, audio encrypted on each
  device, a server that forwards what it cannot read [10].

## Sources

1. https://github.com/marmot-protocol/mdk
2. https://github.com/marmot-protocol/mdk/blob/marmotkit-v0.21.0/crates/marmot-uniffi/README.md
3. https://github.com/marmot-protocol/mdk/blob/master/crates/marmot-c/README.md
4. https://webrtc.org/getting-started/turn-server
5. https://github.com/livekit/webrtc-xcframework
6. https://github.com/webrtc-sdk/android
7. https://github.com/n0-computer/iroh
8. https://github.com/soapbox-pub/armada/blob/main/README.md
9. https://github.com/marmot-protocol/marmot/blob/master/transports/nostr.md#nip-44-and-event-size
10. https://discord.com/blog/meet-dave-e2ee-for-audio-video
11. https://github.com/marmot-protocol/mdk/blob/marmotkit-v0.21.0/crates/marmot-uniffi/DISTRIBUTION.md
12. https://github.com/stasel/WebRTC
13. https://developers.cloudflare.com/realtime/turn/
14. https://github.com/nostr-protocol/nips/blob/master/README.md#event-kinds
15. https://github.com/marmot-protocol/mdk/releases
16. https://github.com/livekit/rust-sdks/releases/tag/webrtc-a6e4448
