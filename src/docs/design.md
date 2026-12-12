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
| Relay | Akira's own strfry relay on their Raspberry Pi 5, which every member's device reaches through Tailscale Funnel at `wss://raspi5.tailfe8ffc.ts.net`. It stores what a Kannu group needs from the keys on its member list, see [The Pi relay](#the-pi-relay). Not in `defaultRelays` until the relay test passes on it alone | Akira, 2026-12-12: "ill use this relay for kohina" (Kohina is Kannu), then "a, Funnel", when asked how the group's other members reach it |
| Guest rooms | A temporary voice room that people outside the group join from a browser by a link, with direct links as in the group's room, see [Guest rooms](#guest-rooms) | Akira, 2026-12-08, below |
| Big files | A file of gigabytes goes from one device to another over iroh, with its offer as a custom event in the group, see [Big files](#big-files). Not built | Akira, 2026-12-10: "b, iroh" |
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

### A test relay on the Mac

Akira, 2026-12-09: "Test relay on Mac", when asked what to do about `relay.primal.net`, which
still timed out a publish at 21:26 on 2026-12-08, and "Yes, start it" to the program. It is
nostr-rs-relay 0.10.0 [23] in a Docker container named `kannu-test-relay`, reachable only from
the Mac itself at `ws://127.0.0.1:7777`, with its data inside the container. On 2026-12-09 both
relay tests passed on it: two accounts chatted in a group and linked in its voice room in 14
seconds, and a key signed in a second time.

The CachyOS desktop runs the same relay since 2026-12-12, in rootless Docker 29.10.1, whose daemon
runs as Akira's own user. Akira, 2026-12-12: "also we should probably install docker on this
machine", then "a, rootless Docker" over the `docker` group and Podman. The Linux relay test
starts the container with `--rm` and removes it after, so its throwaway accounts go with it.
`src/docs/development.md` has the setup.

What MarmotKit takes as a relay, from MDK's source [24]:

- Every relay needs TLS. `ws://` passes only for the device itself, 127.0.0.1 or localhost, and
  only when the runtime is opened with the relay policy `allowLoopback`, which
  `KannuConfiguration.allowsLoopbackRelays` asks for. The relay tests turn it on when every relay
  they are given is on the device itself; the apps never do.
- An address that is a private number, such as 192.168.0.101, is refused under `wss://` too.
- A name under `wss://` passes, whatever it resolves to.

So this relay serves tests whose accounts all run on the Mac. An iPhone reaches a relay on the
Mac only by a name with a certificate.

An iPhone simulator on the Mac shares the Mac's own address and reaches the relay. Akira,
2026-12-09: "Simulator on the Mac", when asked how the screen sharing test gets a working relay.
A debug build of either app started with the launch argument `-KannuTestRelay
ws://127.0.0.1:7777` uses that relay alone, for its own, its inbox and its discovery relays, and
keeps its accounts under a storage root and a keychain service of their own, so the accounts of
the app's normal runs stay as they are. A release build ignores the argument. On 2026-12-09, on
an iPhone 17 simulator booted without a window:

- Both relay tests passed against the test relay: two accounts chatted and linked in the voice
  room in 18 seconds.
- The iPhone app, started with the argument, made a new key, and the relay held that account's
  events.

On 2026-12-10 the signed Mac app, started with the argument, was in a room with the simulator's
app. Akira's yes covered Kannu's window, the microphone and clicks sent to the Mac for about 10
minutes:

- The Mac app in its sandbox made a new key on the test relay. The simulator's app created a
  group and invited that account. The invitation showed in the Mac app within 3 seconds, and
  accepting it joined the group.
- Both joined the group's voice room in the same second. The hello, the offer of 3987 bytes and
  the answer of 3815 bytes passed through the relay within a second. macOS asked the Mac app
  for no microphone permission again.
- No link formed. macOS asked whether SimulatorTrampoline.xpc may access the microphone, its
  question for the simulator, and nobody answered it. 10 seconds after the simulator's app had
  asked for the microphone it was ended by an abort in `AURemoteIO::Initialize`, at
  `_ReportRPCTimeout`, by its crash report. The Mac app's link failed 15 seconds after it began
  connecting. That the unanswered question timed the audio unit out is read from the crash
  report and the two times and is not tested: a join with the question answered settles it.
- macOS also asked whether Kannu.app may accept incoming network connections, the firewall's
  question, which stayed unanswered too. Whether a link between two apps on the Mac needs it
  is not checked.
- The share button was not pressed, so no picture was sent.

A second run the same day, with the same builds and the same steps, after Akira's yes to another
10 minutes. macOS asked nothing this time: its microphone question had ended by itself 3 minutes
after it came up, with an answer this session cannot read, and the firewall's list held
Kannu.app as allowed.

- Neither app was ended, which fits the reading above of the first run's abort.
- The link was connected on the Mac half a second after its hello and on the simulator within a
  second. The offer was 3983 bytes and the answer 3671.
- [Screen sharing](#screen-sharing) has what the share showed.

After those runs the relay held events of seven kinds: 0, the profile; 3, the follow list;
10002 and 10050, the relay lists; 30443, the KeyPackage; 1059, the wrapped invitation; and 445,
the group message. The first five are not encrypted, and every account publishes them when it
is made.

### The Pi relay

Akira's Raspberry Pi 5 runs strfry 1.1.3 since 2026-12-12, from a kit kept outside this
repository: Raspberry Pi OS Lite 64-bit, unattended upgrades, and strfry on 127.0.0.1:7777 with
Tailscale as the one way in. It was set up for Akira's encrypted notes and stored only the NIP-44
content of its owner's key. Akira, 2026-12-12: "ill use this relay for kohina", then "a, Funnel",
when asked whether the group's other members reach it through Tailscale Funnel or through the Pi
shared to each member's own tailnet.

What it stores for Kannu, from Marmot's Nostr binding [33]. Rows: Claude, 2026-12-12.

| Event | Signed by | Stored when |
| --- | --- | --- |
| Profile 0, follow list 3, relay lists 10002 and 10050, KeyPackage 30443, deletion 5, backup pointer 30078 | The account | The key is on the member list |
| Gift wrap 1059, the invitation | A one-time key | A `p` tag names a member or the owner, its content is NIP-44, and that key has had fewer than 30 in the last minute |
| Group message 445 | A new one-time key for each event | Its tags are one `h` of 64 hex digits and at most one `expiration`, its content is base64 of at least 28 bytes, its key is no member's, and the group under that `h` has had fewer than 120 in the last minute |

Why a group message is taken from any key: Marmot signs each one with a key made for it alone,
so no relay can tell a member's from a stranger's, and the binding leaves admission to the
relay [33]. NIP-42 sign-in does not help on strfry 1.1.3: it asks a client to sign in only when
an event marked protected arrives, and tells the write policy who signed in only for such an
event (`src/apps/relay/RelayIngester.cpp` at the tag). A list of allowed group ids would break
when a group's id changes, which the binding allows. The limit per group keeps a stranger who
read a group's id from filling the Pi's card; such a flood still holds up that group's own
messages for the minute.

The member list is `/etc/strfry/members` on the Pi, one npub per line, read again at every
event. The admin account owns it, so a key is added over SSH with no sudo. A line
`open-until <unix time>` lets every key in as a member until that time, for the relay test's
throwaway accounts, and closes by itself.

On 2026-12-12 the policy gave the expected answer to 34 checks of sample events, on the desktop
and on the Pi. At 14:46 the kit's `setup.sh` installed it in the Pi's relay and switched on
Funnel. Funnel's first start asked for an approval on Tailscale's admin page, which edited the
tailnet's policy file to let its members use Funnel. From Akira's CachyOS desktop, which has no
Tailscale, the relay's address resolved to Tailscale's Funnel servers and answered with its
information document, and both Linux relay tests passed through it, see
[What the Linux tests showed](#what-the-linux-tests-showed).

What Funnel exposes, from Tailscale's Funnel page [34], read 2026-12-12:

- The relay on port 443 of a public address. Tailscale's Funnel servers stand in front of it,
  so the home connection's address stays hidden, and they pass the TLS connection through to
  the Pi without reading it. Funnel's bandwidth has limits nobody can set; the figure is not
  checked.
- Every stored event, to anyone who has the address: strfry 1.1.3 limits no reads. That is the
  members' keys, profiles, relay lists and KeyPackages, who receives an invitation, each group's
  id, and the times and sizes of its messages. The contents stay encrypted. The name was public
  before Funnel: its certificate is in the certificate transparency logs.
- Against `relay.primal.net`, the same reads are open and the writes are tighter.

Not checked: whether MDK answers a NIP-42 sign-in, which a read limit later would need
(`restrictedReadKinds` is on strfry's master since commit b6f9284b, in no release). Not built:
a copy of the relay's data that leaves the Pi.

The alternative, the Pi shared to each member's tailnet, keeps strangers off it, at the cost of
a Tailscale account and Tailscale switched on for every member on every device, one VPN at a
time on a phone, and Akira seeing each member's Tailscale email address.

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

On 2026-12-10, over `relay.primal.net`:

- Both relay tests passed on the Mac at 08:07, in 9 seconds, so the slow answers of 2026-12-08
  were gone.
- At 08:21 the signed Mac app, on its normal account, found the iPhone's join, 18 seconds old,
  in a group's voice room and joined it twice, 41 seconds apart. MarmotKit answered
  `published` to the first join. The iPhone sent no offer in the 39 and 40 seconds the Mac
  waited, so no link formed and nothing was shared. The iPhone's log could not be fetched, and two
  minutes later the Mac listed the phone as unavailable. Akira had been asked to keep the
  phone unlocked on the chat.
- The phone's log, fetched later, has no line between its own join at 08:21:05 and 08:25:32,
  when it left and joined again without having been started anew. Two seconds later it took
  the Mac's two joins, 222 and 181 seconds old, and dropped them as too old. So the app ran no
  code in between. That iOS had paused it with the phone locked is a reading of the log, not
  tested: a room joined alone on a phone that is then locked on purpose settles it.
- At 08:25:51 the Mac joined that room again. The phone's offer of 4380 bytes came within a
  second, the Mac answered with 3816 bytes, and both ends were connected by 08:25:53.
  [Screen sharing](#screen-sharing) has the share that followed.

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
- A device that can neither share nor show a screen yet, as the Linux app of 2026-12-10, keeps the
  section all the same: it offers it and answers it open both ways, with the codecs the Mac
  offers, sends nothing on it, and shows nothing that arrives on it. Claude, 2026-12-10: so every
  offer still has the section, as the first rule says, the Mac's link to such a device stays a
  link like any other, and the device shows a share as soon as it can draw one, with no change to
  what it sends. The cost: a device that shares sends its pictures to one that drops them.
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
| What the picker allows | One display, one app or one window. The whole display stays on offer: Akira, 2026-12-10, "Yes, keep it", when asked "Should the Mac's sharing picker keep offering the whole display?". Changing the content from the menu bar while sharing is switched off | A full-screen game or the whole desktop is shared as a display. The running capture is not moved to new content |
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

On 2026-12-10 the signed Mac app and the iPhone simulator's app joined a room on the test relay
and formed no link, for the reason [A test relay on the Mac](#a-test-relay-on-the-mac) gives, so
the share was not tried. In a second run the same day the two linked, and the Mac app shared
twice. The session pressed the app's buttons and the picker's through the Mac's accessibility
interface:

- Kannu's own window, 900 by 600 points, chosen with the picker's button for that window. Its
  picture was on the simulator 1.1 seconds after the share began, above the chat's messages,
  with the pointer in it, and the row of the Mac's account showed the sharing mark. The window
  did not change and its picture stayed on for the 29 seconds the share ran. A tap filled the
  simulator's display with it and hid the status bar, and a tap closed it. The screen went off
  within 4 seconds of the share's end.
- Before that, the whole display, 1470 by 956 points, for 63 seconds. Nobody chose it by a click
  the session sent: 8 seconds after the picker came up, while the session had only read it and
  moved the pointer, the picker closed with the display chosen. What chose it is not known,
  and the test below did not find it. The simulator's screen came on after 1.8 seconds, went
  off 3 seconds later and came on again 42 seconds after that, until the share was stopped. Why
  no picture arrived in those 42 seconds is not checked.

Sound was not checked in either run: the Mac's output was muted and nobody listened.

Later that day, at 09:20, a test for what had chosen the display: the Mac app on the test
relay, alone in the room, with the picker brought up once and left up for 85 seconds.

- Untouched for 33 seconds, with the pointer at rest over Kannu's window and Kannu in front,
  the picker stayed up and chose nothing.
- Return and Space chose nothing. Escape closed the picker, so a key does reach it.
- The pointer moved over Kannu's window, another app's window and the picker's own bar chose
  nothing. Over a window the picker showed its buttons for that window and its app.
- Not tried: a click anywhere, other keys, and a room with another device in it, which the run
  that chose the display had.

On 2026-12-10, from the signed Mac app to the iPhone XR, both on their normal accounts over
`relay.primal.net`, in the room the voice room's section gives for that day:

- The Mac shared Kannu's own window, 900 by 600 points. By the phone's log its screen came on
  in the same second, 08:26:01, stayed on for the 43 seconds the still window was shared and
  went off 3 seconds after the share was stopped.
- Akira saw the Mac's Kannu window on the phone: "Done, it showed", when asked whether it
  showed. The session read the phone's log, not its display. Which codec the two agreed on is
  not checked.

Not tested: a share stopped from the menu bar, landscape, the iPhone staying awake, VP8, a
share to more than one device, and two devices on different networks.

## The Linux app

Started on 2026-12-08 with its library, `kannu_core` under `src/linux/`, which chats through
Marmot C. Since 2026-12-09 it has view models, QML views and an app target, which was first
started on 2026-12-12, on the test relay. Since 2026-12-10 it has the voice room, on WebRTC, tested between engines in one
process and between two accounts over a relay, not yet with the Mac. The plan below is Claude's of 2026-12-08, written on the Mac. The
column Checked holds what a session on Akira's CachyOS desktop found the same evening, by the
command, file or source it names. The desktop runs KDE Plasma 6.8.4 (`plasmashell --version`).

| Part | Plan | Checked |
| --- | --- | --- |
| Toolkit | Qt 6, the views in QML, the rest in C++ | Akira's pick, see [Decisions](#decisions). pacman: `qt6-base 6.12.1-1`, `qt6-declarative 6.12.1-1`. The Wayland platform plugin is in qt6-base (`/usr/lib/qt6/plugins/platforms/libqwayland.so`), so `qt6-wayland`, not installed, is not needed |
| Session | | Wayland: `XDG_SESSION_TYPE=wayland`, and `loginctl` shows the session on seat0 with type wayland and desktop KDE |
| Build tools | CMake | pacman: `cmake 4.5.1-1`, `ninja 1.13.2-3`, `gcc 16.2.1+r23+gd564253eb6c8-1` (`c++` is GCC), `clang 23.1.5-1`, `gtest 1.18.0-1`. Nothing is missing. The library builds with GCC; the WebRTC side needs clang, see WebRTC |
| Folder | `src/linux/`, built with CMake: a library with everything that is not a view, and the app with the QML views, as `KannuCore` and `Kannu` are on the Mac | The library, the view models and the app with its views are built, see [The Linux build](#the-linux-build). The app has not been started: started for real it opens a window and reaches the keyring |
| Marmot | Marmot C from the MDK release the Apple app's MarmotKit comes from, linked as `libmarmot_c`. One class talks to it, behind an interface, as `KannuClient` does behind `ChatService` | Release `marmotc-v0.21.0` holds `marmot-c-linux-x86_64-0.21.0.zip`, 233 MB, and its `.sha256`, which matched [15]. It and `marmotkit-v0.21.0` are tags of one MDK commit, `abf100f10`, so both apps run one runtime. The archive holds `libmarmot_c.so` (111 MB, no SONAME, its newest glibc symbol version 2.39), `libmarmot_c.a` (687 MB), `marmot.h`, a pkg-config file, the guide [3] and API references for C and for the Swift and Kotlin bindings. Every MarmotKit call of `KannuClient.swift` has a C counterpart, see [Marmot C against MarmotKit](#marmot-c-against-marmotkit) |
| WebRTC | Google's WebRTC as LiveKit builds it for Linux, the build the Apple app uses for Mac and iPhone. One class uses it, behind an interface, as `WebRTCCallEngine` does behind `CallEngine` | `webrtc-linux-x64-release.zip` of LiveKit's release `webrtc-a6e4448`, 156 MB, with the SHA-256 GitHub lists for it [16]. It is WebRTC M150: the build script syncs the `m150_release` branch of `webrtc-sdk/webrtc` [17], and the release is named for that branch's head when it was made, commit `a6e44487fb` of 2026-12-01. The Apple app's 150.7871.10 is commit `45da21b2e4` of the same branch [18], two commits later; one of the two turns on post-quantum key exchange in DTLS, X25519MLKEM768, by default [19], so the Mac offers it and Linux does not. Not checked: that the two link, which DTLS should allow by falling back to a group both have. The archive holds `lib/libwebrtc.a` (86 MB), 53047 files of headers (520 MB, 52162 of them `.h`), `args.gn`, two ninja files and `LICENSE.md`. It is built with Chromium's own libc++ (`use_custom_libcxx = true`, namespace `std::__Cr`), whose compiled code is inside `libwebrtc.a` and whose headers ship beside it [20]. A program that makes a PeerConnectionFactory with WebRTC's dummy audio device, a PeerConnection and an offer compiles with clang 23 against those headers and links, alone and with Qt 6, see [The Linux build](#the-linux-build) |
| Sound | The microphone and the speakers through WebRTC's own audio device code | 2026-12-10: the app's engine uses WebRTC's Linux audio device; the tests use a silent device of Kannu's own, see [The Linux build](#the-linux-build). PipeWire: pacman `pipewire 1:1.6.12-1`, `pipewire-pulse 1:1.6.12-1`, `wireplumber 0.5.19-1`, no `pulseaudio`; `pactl info` names the server "PulseAudio (on PipeWire 1.6.12)". `libwebrtc.a` holds WebRTC's PulseAudio and ALSA devices, which load `libpulse.so.0` or `libasound.so.2` when they start, and `libpulse 17.0` is installed. Not checked: that a call's sound works, which needs the microphone |
| Screen capture | The desktop portal's screen cast, which shows the system's own picker and hands over a PipeWire stream, so Kannu lists no windows itself, as on the Mac | pacman: `xdg-desktop-portal 1.22.1-2`, `xdg-desktop-portal-kde 6.8.4-1`, running as the user services `xdg-desktop-portal` and `plasma-xdg-desktop-portal-kde`. The KDE backend serves ScreenCast, and the portal reports ScreenCast version 6 with monitor, window and virtual sources (`busctl --user get-property`, `AvailableSourceTypes` 7). WebRTC is built with `rtc_use_pipewire = true` and loads `libpipewire-0.3.so.0` at run time; `libpipewire 1:1.6.12-1` is installed. Not tried: a screen cast, which brings up the picker |
| Keys | The desktop's keyring, never a file of Kannu's own | Marmot C keeps account keys in the Secret Service over D-Bus, through `zbus-secret-service-keyring-store` [21], under the deployment's keychain service, unless the app passes a store of its own. Here KWallet's `ksecretd` owns `org.freedesktop.secrets` on the session bus (`busctl --user list`). Marmot C keeps no other key there: each database key is derived from the account's secret and a salt of that database [22]. Not tried: a key in the Secret Service; the tests leave it untouched |
| Texts | Written in the QML views and marked for translation there. The library returns typed values, never sentences | The library and the view models return typed values. The views hold every text, in English through `qsTr`, and `views/Texts.qml` turns the typed values into words, as `Texts.swift` does on the Mac. No translation exists yet |
| Tests | Of the library alone: no window, no keyring, no microphone, no picker and no network, as on the Mac. The relay tests run only when asked for | Built for the library and, since 2026-12-09, for the view models over a fake `ChatService` under `QT_QPA_PLATFORM=offscreen`. Since 2026-12-10 for the voice room too, with real WebRTC engines that use the silent device and loopback addresses, see [What the Linux tests showed](#what-the-linux-tests-showed) |

The order within the app is the one for every platform: chat first, then the voice room, then
screen sharing, then the map. The first step before any view: a test in which two accounts made
through Marmot C chat in a group over the relay, as `RelayIntegrationTests` does on the Mac, and
one in which an account made by the Linux library chats with the Mac app. The first is built, the
second is not. The same holds for the voice room: two Linux accounts link over the relay, a Linux
device and the Mac have not.

The voice room and screen sharing follow the rules in [The voice room](#the-voice-room) and
[Screen sharing](#screen-sharing). Where a rule there turns out to say too little for a second
implementation, the rule is made clearer there first.

### The Linux build

All rows: Claude, 2026-12-08, apart from those that name 2026-12-09 or 2026-12-10.

| Part | Decision | Why |
| --- | --- | --- |
| Library | `kannu_core`, a static library in C++20 that uses no Qt: the models, `ChatService` and `KannuClient`, which is the one class that calls Marmot C. The view models are a Qt layer over it, `kannu_models` below | The QML views need QObject view models, while the client below them could serve a Windows app on another toolkit, see [Open](#open) |
| Threads | Every `ChatService` call blocks until Marmot C answers. The chat list, a conversation and the group events reach handlers on threads of the client, each a `Subscription` that stops when it is destroyed | Marmot C's calls block, by its guide's rules [3]. The app makes them off its UI thread |
| Marmot C | `libmarmot_c.so` of the release archive, which CMake downloads into `src/linux/build/deps` and checks against the SHA-256 in `src/linux/CMakeLists.txt` | The static library is 687 MB. The `.so` has no SONAME, so it is linked by name and found through the build's RPATH. How an installed app finds it is open |
| Storage | `$XDG_DATA_HOME/kannu/marmot`, or `~/.local/share/kannu/marmot` when that is unset or relative, mode 700, the path with its links resolved | The place the XDG Base Directory spec gives user data. Marmot C refuses a root with a link in its path: "open directory component ... Not a directory", in the test of 2026-12-08 |
| Account keys | Marmot C's default, the Secret Service, under the service `app.kannu` | As on the Mac. The tests pass their own store and point the session bus at a socket that does not exist, so a call that reached for the keyring would fail |
| Services and what others can see | As on the Mac: the neutral deployment, attachments left to the app, no avatar fetches, no client name | See [The Mac and iPhone app](#the-mac-and-iphone-app) |
| Sign-in | 2026-12-09: signing in with an existing key as `KannuClient.swift` does it, through Marmot C's onboarding calls, with the same steps, actions and relay proposals. The client checks the nsec's bech32 checksum itself and wipes the key from memory after Marmot C took it. A cancelled sign-in cancels the onboarding and removes the account, so its key leaves the store | Marmot C answers a malformed key such as `nsec1notakey` with status 31, a runtime fault, not `INVALID_IDENTITY` (test of 2026-12-09), so the client could not tell a wrong key from a broken runtime without its own check |
| View models | 2026-12-09: `kannu_models`, a static Qt library under `src/linux/models/` and the QML module `Kannu.Models`, with one QObject per screen as the Swift view models have it: `SessionModel` for onboarding, `SignInModel`, `ChatListModel` with the invitations, `ConversationModel`, `NewGroupModel`, `InviteModel` and their `MemberEntry`. The voice room, screen sharing and the map are left out | The views stay bindings, and the models are tested without a window |
| Typed values | 2026-12-09: the models give enums, never sentences. They are in the namespace `KannuEnums`, which QML knows as `Kannu`, as in `Kannu.Phase.Ready`, and `static_assert`s keep their order in step with the library's | The texts live in the views, as on the Mac. QML needs enum values that start with a capital, while the library's start in lower case |
| Who makes a model | 2026-12-09: `SessionModel` makes each screen's model and replaces the previous one of its kind; before an account is signed in it makes none | A model needs the account and the service, which QML has no business holding. A replaced model is deleted, which ends its subscription |
| Threads in the models | 2026-12-09: each `ChatService` call runs on Qt's global thread pool, and its answer is posted back to the main thread, where a `QPointer` made on that thread drops it if the model is gone | The calls block (Threads, above), and a view can close before Marmot answers |
| Lists | 2026-12-09: the chats, the messages and the members are list models that compare ids. While the ids shown stay in order, changed rows are updated in place and new ones added at the end; otherwise the list is reset | Marmot hands over whole snapshots. Updating in place keeps the scroll position and the selection when a message arrives |
| Views | 2026-12-09: QML under `src/linux/views/`, the module `Kannu.Views`, on Qt Quick Controls with no logic beyond bindings and calls into the models. Text that other people wrote, such as names and messages, is shown as plain text | A Label's default text format guesses rich text, which would let a member's name or message carry markup |
| Style | 2026-12-09: the app sets no style and is a `QApplication`. On Plasma, plasma-integration's platform theme then sets `org.kde.desktop` from qqc2-desktop-style, or `org.kde.union` when the widget style in `kdeglobals` is Union; a `QGuiApplication` would get `org.kde.breeze`. `QT_QUICK_CONTROLS_STYLE` overrides it. Elsewhere Qt's own default applies. Installed here: `qqc2-desktop-style 6.32.0-1`, `qqc2-breeze-style 6.8.4-1`, `union 6.8.4-1`, `kirigami 6.32.0-1`, and Qt's Basic, Fusion, Material, Universal, Imagine and FluentWinUI3. This desktop's widget style is Breeze (`widgetStyle=Breeze` in `~/.config/kdeglobals`), so the app gets `org.kde.desktop` | So the desktop's own style and colour scheme apply on KDE Plasma. `KdePlatformTheme::setQtQuickControlsTheme` in plasma-integration 6.8.4 [25] |
| Buttons and colours | 2026-12-09: every button shows its text, with an icon from the theme beside it where one fits. The views set two colours of their own: the message bubbles' tints and Breeze's negative red, `#da4453`, for a message not sent and a wrong key | Under Fusion with no icon theme, icon-only buttons were drawn empty. A Page's palette left the colour scheme's text colour out: text coloured from it came out near black on Breeze Dark |
| Window | 2026-12-09: at least 560 pixels wide, with the chat list and the open conversation side by side, at least 240 and 280 wide | There is no narrow layout yet |
| App | 2026-12-09: the executable `kannu`, `app/main.cpp`, which hands `SessionModel` a `KannuClient` over `Configuration::standard()`. Built, never started in the session that made it. First started on 2026-12-12, see [What the Linux tests showed](#what-the-linux-tests-showed) | Started for real it opens a window and reaches the keyring |
| Pictures of the views | 2026-12-09: `kannu_view_shots`, which loads each screen over the fake service with sample data under the offscreen platform and Qt's software renderer and saves a PNG of it. It sets `org.kde.desktop` itself unless `QT_QUICK_CONTROLS_STYLE` names another, and the Breeze icons | The offscreen platform loads no platform theme, so nothing else would pick the style the app gets on Plasma |
| WebRTC | Behind one shared library of Kannu's own that exports C functions only. It is built with clang against WebRTC's libc++, with every symbol of `libwebrtc.a` hidden (`-Wl,--exclude-libs,ALL`). Qt, `kannu_core` and the app use the system's libstdc++ | Two standard libraries meet in one program. Linked straight into a Qt program, WebRTC's `operator new` and `operator delete` became the program's, for Qt too (`nm -D` showed `_Znwm` and `_ZdlPv` exported). Sealed, the library exported one symbol. LiveKit's build script calls the libc++ an ABI contract: libstdc++ lays out `std::span` differently [20] |
| The sealed library | 2026-12-10: `libkannu_webrtc.so` from `src/linux/webrtc/`, a CMake project of its own that the main build runs through `ExternalProject` with clang, so `kannu_core` and the app stay on GCC. CMake downloads the archive into `src/linux/build/deps` and checks its SHA-256. The library links with `-nostdlib++`, a version script that exports `kannu_call_*` alone, `-z defs` and `--gc-sections`. Its C API in `kannu_webrtc.h`: an engine with options, start, stop, mute, offer, answer, accept, close and audio counters per link, link states through a callback, and strings the caller frees with `kannu_call_string_free` | One CMake project has one C++ compiler. Only C types cross the boundary, so no `std::string` of one library reaches the other. `-z defs` makes a symbol the library lacks a link error instead of a fault at run time |
| Call engine | 2026-12-10: `CallEngine` in `kannu_core`, the interface the room uses, and `WebRTCCallEngine` over the C API, as `CallEngine` and `WebRTCCallEngine` are on the Mac. Options: STUN servers, sound from the devices or silent, loopback addresses only, and how long a description waits for candidates | The room's rules are tested against a fake engine, as on the Mac |
| Silent sound | 2026-12-10: with silent sound the engine uses an audio device of Kannu's own that hands WebRTC 10 ms of silence at 48 kHz every 10 ms and drops what it is given to play. WebRTC's audio processing runs only with the real devices | WebRTC's `AudioDeviceModuleDefault`, the base of its dummy device, does nothing in each of its methods (its header), so no audio packet would leave a test's link and the tests could not count them as the Mac's do. Echo cancellation and noise suppression act on a microphone, which a test never opens |
| Microphone | 2026-12-10: starting the engine with the devices fails with `microphoneUnavailable` when WebRTC finds no device to record from, and the room is not joined. The view says so | As on the Mac, nobody sits in a room unheard without knowing. Linux asks no permission, so the one case is a missing device. Not checked on a machine without a microphone |
| Candidates | 2026-12-10: as on the Mac: UDP only, gathered once, and a description goes out when gathering is done or after 2 seconds. The STUN server is `Configuration::defaultStunServers()`, Cloudflare's, as the Mac's. With loopback only, the engine gathers on the loopback interface and keeps only candidates on 127.0.0.1 or ::1 in its descriptions; the tests also pass no STUN server | Two platforms that gather alike link alike. The tests stay off the network |
| Video section | 2026-12-10: every offer has a video section open both ways with H.264 first, then VP8 and their rtx, red and ulpfec entries, as the Mac's; the answer keeps it. The engine sends nothing on it and draws nothing from it, see [Screen sharing](#screen-sharing) | The rule there for a device that draws no screen yet |
| Events and rules | 2026-12-10: `CallSignal` writes and reads the four events of [Events](#events) as the Swift `CallSignal` does, with sorted keys. `VoiceRoom` holds the rules of [Rules](#rules), as `VoiceRoomModel` does on the Mac, without the screen. A small JSON reader and writer of its own, `core/src/json.cpp`, strict to RFC 8259 and at most 32 levels deep, reads the events | `kannu_core` had no JSON library, and the events are small. A reader that refuses what Swift's `JSONDecoder` refuses keeps the two platforms' rules alike |
| Threads in the room | 2026-12-10: one lock guards the room's state. Calls into the engine and the service, which block, run on threads of the room's own, and so do the 30-second timers; the room's destructor leaves the room and waits for them all. Ending a subscription of the client, the engine or the room waits for a handler of it that runs (`kannu/listeners.h`) | So no handler runs on a room that is gone. `KannuClient`'s event subscription did not wait before |
| The room in the app | 2026-12-10: `VoiceRoomModel` in `kannu_models`, one per account, which `SessionModel` makes when it is given an engine factory; the app gives it `WebRTCCallEngine` with its defaults. The bar of the voice room is above a group's messages and, while the device is in a room, below the chat list with the room's chat, mute and leave, as `VoiceRoomView.swift` and `ChatsView.swift` have it. There is no share button | A call goes on while another chat is open, as on the Mac |
| Test doubles | 2026-12-10: the fake `ChatService` moved to `core/testing/`, the library `kannu_testing`, with group members, group events and a hub that hands one account's events to every account's fake; beside it a fake `CallEngine` | The room's tests in `kannu_core` need them, and the model tests and the pictures keep using them |
| Video codecs | The app builds its own codec factories from WebRTC's template headers: H.264 through OpenH264 and FFmpeg, and VP8 | `libwebrtc.a` has neither `EnableMediaWithDefaults` nor built-in video factories: the probe's first link failed on the former |
| Test relay | 2026-12-12: `Configuration::allowsLoopbackRelays` gives Marmot C the relay policy `MARMOT_RELAY_POLICY_ALLOW_LOOPBACK`, which lets `ws://` through at 127.0.0.1 and localhost, as `KannuConfiguration.allowsLoopbackRelays` does on the Mac. The relay test turns it on when every relay it is given is on this machine. A build without `NDEBUG` started with `--test-relay <address>` uses that relay alone, under the storage root `marmot-test` and the keyring service `app.kannu.test`; a build with `NDEBUG` ignores the argument | As on the Mac: a relay test runs on a relay that no public relay's slow day stops, and the app's normal accounts stay apart |
| Tests | GoogleTest, run by ctest | On the desktop already, and ctest runs each test in a process of its own |

How the WebRTC probe was built, so the call step can start from it. The compiler is clang 23 with
`-std=c++20 -fno-exceptions -nostdinc++`, WebRTC's libc++ headers as system headers
(`include/third_party/libc++/src/include`, `include/third_party/libc++abi/src/include`), the
includes `include`, `include/buildtools/third_party/libc++`, `include/out-x64-release/gen`,
`include/third_party/abseil-cpp`, `include/third_party/libyuv/include`, and the defines
`WEBRTC_POSIX`, `WEBRTC_LINUX`, `WEBRTC_USE_H264`, `NDEBUG`,
`_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_EXTENSIVE`,
`_LIBCPP_DISABLE_VISIBILITY_ANNOTATIONS`, `_LIBCXXABI_DISABLE_VISIBILITY_ANNOTATIONS`,
`_LIBCPP_INSTRUMENTED_WITH_ASAN=0` and `ABSL_ALLOCATOR_NOTHROW=1`, all as WebRTC's own ninja
files have them. It links with `-nostdlib++ -pthread`, `libwebrtc.a`, `-ldl -lm -lX11`; `libX11`
answers `XOpenDisplay` and `XQueryKeymap`. Not tried: GCC against WebRTC's headers.

### Marmot C against MarmotKit

Every MarmotKit call `src/apple/KannuCore/Sources/KannuCore/Client/KannuClient.swift` makes, with
its counterpart in `marmot.h` of Marmot C 0.21.0. None is missing. Two differences hold
throughout: an error is a `MarmotStatus` with its text from `marmot_last_error_message`, and a
subscription has a blocking `next` with a timeout, or a callback, in place of `nextCancellable`.

| MarmotKit | Marmot C |
| --- | --- |
| `marmotDeploymentNeutral()`, `keychainService` | `marmot_deployment_neutral`, `marmot_deployment_set_keychain_service` |
| `MarmotOptions` with a `SecretStore`, `.hostManaged` attachments, `disablePublicAvatarAcquisition` | `MarmotClientOptions` with a `MarmotSecretStore` table of callbacks, `MARMOT_ATTACHMENT_ACQUISITION_MODE_HOST_MANAGED`, `disable_public_avatar_acquisition` |
| `Marmot.newWithConfiguration` | `marmot_client_new_with_configuration` |
| `start`, `shutdownAndClose`, `storageIsClosed`, `notifyConnectivityRestored` | `marmot_client_start`, `marmot_client_shutdown_and_close`, `marmot_storage_is_closed`, `marmot_notify_connectivity_restored` |
| `subscribeEvents` | `marmot_subscribe_events`, `marmot_events_subscription_next` |
| `listAccounts`, `createIdentityWithProfile`, `accountSetupReadiness`, `removeAccount` | `marmot_list_accounts`, `marmot_create_identity_with_profile`, `marmot_account_setup_readiness`, `marmot_remove_account` |
| `npub`, `displayName`, `defaultProfilePseudonym`, `normalizeMemberRef` | `marmot_npub`, `marmot_display_name`, `marmot_default_profile_pseudonym`, `marmot_normalize_member_ref` |
| `beginOnboarding` with `OnboardingOptionsFfi` | `marmot_begin_onboarding_with_options` with its two flags |
| `onboardingSnapshot`, `subscribeOnboarding`, `runOnboarding` | `marmot_onboarding_snapshot`, `marmot_subscribe_onboarding` with `marmot_onboarding_subscription_snapshot` and `_next`, `marmot_run_onboarding` |
| `retryOnboardingStep`, `continueOnboardingWithout`, `proposeOnboardingRecommendedRelays`, `cancelOnboardingRepair` | `marmot_retry_onboarding_step`, `marmot_continue_onboarding_without`, `marmot_propose_onboarding_recommended_relays`, `marmot_cancel_onboarding_repair` |
| `approveOnboardingRepair`, `approveOnboardingRepairInEpoch` | `marmot_approve_onboarding_repair`, `marmot_approve_onboarding_repair_in_epoch` |
| `acknowledgeOnboardingSingleDevice`, `acknowledgeOnboardingSingleDeviceInEpoch` | `marmot_acknowledge_onboarding_single_device`, `marmot_acknowledge_onboarding_single_device_in_epoch` |
| `cancelOnboarding` | `marmot_cancel_onboarding` |
| `createGroup`, `inviteMembers`, `acceptGroupInvite`, `declineGroupInvite`, `groupMembers` | `marmot_create_group`, `marmot_invite_members`, `marmot_accept_group_invite`, `marmot_decline_group_invite`, `marmot_group_members` |
| `openChatListWindow` | `marmot_open_chat_list_window`, `marmot_chat_list_window_subscription_snapshot` and `_next` |
| `openConversationWindow` | `marmot_open_conversation_window`, `marmot_conversation_window_subscription_snapshot`, `_next` and `_cancel` |
| `sendTextWithClientToken`, `markTimelineMessageRead`, `sendCustomEvent` | `marmot_send_text_with_client_token`, `marmot_mark_timeline_message_read`, `marmot_send_custom_event` |

`kannu_core` calls all of them, the sign-in ones since 2026-12-09. The Mac's relay test also calls
`createIdentity` and `revealNsec`, which are `marmot_create_identity` and `marmot_reveal_nsec`.

### What the Linux tests showed

On 2026-12-08, on the CachyOS desktop.

- The 23 tests of `kannu_core` pass in 0.1 seconds, and pass again inside a namespace with no
  network (`unshare -rn`). They open Marmot C's real runtime on a temporary root without starting
  it, and map hand-made Marmot C records. A second client on the same root is refused with
  `RuntimeBusy`, as on the Mac.
- The WebRTC probe made a PeerConnectionFactory with the dummy audio device, a PeerConnection
  with an audio and a video section, and an offer of about 4470 bytes with opus, VP8 and H.264, alone
  and inside a Qt 6 program that also linked Qt Qml and Qt Quick. It loaded neither `libpulse`,
  `libpipewire` nor `libasound` (`LD_DEBUG=files`).
- The relay test over `relay.primal.net`, started at 19:17:10 EET: both accounts were created,
  and Alice's was not published within the test's 60 seconds, so the test stopped there. That
  run logged nothing more; the log of Marmot's faults was added after it.
- The same test over `nos.lol` at 19:19:37 EET: both accounts were published within a second,
  and Bob was reported not added, `lookupIncomplete`, as `nos.lol` reported the Mac's invitee,
  see [Relays](#relays). So this client publishes accounts. Alice's staying unpublished on
  `relay.primal.net` matches the Mac's failed publishes there the same afternoon, see
  [What the tests showed](#what-the-tests-showed), whose open question holds here too.
- The relay test over `relay.primal.net` again at 20:05:00 EET, with the log of Marmot's faults:
  for both accounts Marmot reported "generated account publication retry scheduled: transport"
  after 13 and again after 29 seconds, then "generated account publication deferred: transport"
  after 41 seconds. Alice's account stayed `publishing` until the test stopped after 62
  seconds. The first fault came after 13 seconds, as the Mac's "publish failed: send event timed
  out" did that afternoon.

On 2026-12-09, on the same desktop.

- ctest runs 61 tests in 0.8 seconds: 33 of `kannu_core`, of which the 2 relay tests are skipped
  unless asked for, and 28 of the view models over the fake service. All pass, and pass again
  with no network (`unshare -rn`).
- The relay tests, run once from 18:57:44 to 18:57:53 EET over `relay.primal.net`, both passed.
  In the chat test, 4.86 seconds, Alice's account was `networkReady` at once and Bob's after a
  second, each text reached the other side within 4 seconds, and the custom event 4242 went out.
  In the sign-in test, 3.65 seconds, an account made by the client was `networkReady` at once; a
  sign-in with its key that was cancelled left no account and an empty store; a second sign-in
  stopped once, at the device notice, which offered Continue and Try again and said other
  sign-ins were possible, and was ready after one answer. So the timeouts on `relay.primal.net`
  of 2026-12-08 did not come back.
- `kannu_view_shots` drew nine screens under `org.kde.desktop` with this desktop's Breeze Dark
  colours, and again under Fusion and under Union. Fixed after looking at them: delivery labels
  and message text near black on the dark scheme, icon-only buttons empty under Fusion, and
  message bubbles one letter wide, as a wrapping text area reports its wrapped width. Left as
  found: under Union the selected chat has no highlight, and buttons and the message field have
  no frame. qmllint reports nothing on the views.

On 2026-12-10, on the same desktop.

- `libkannu_webrtc.so`, 17 MB, exports the 11 functions `kannu_call_*` and nothing else
  (`nm -D --defined-only`). Of the C++ runtime it imports only glibc's `__cxa_atexit` and
  `__cxa_finalize`, and it needs `libX11`, `libm`, `libgcc_s` and `libc`, no `libstdc++`
  (`readelf -d`). The app `kannu` imports `_Znwm` and `_ZdlPvm` from `libstdc++`, and with
  `LD_DEBUG=bindings` the tests' own code, `libQt6Core`, `libQt6Qml` and `libQt6Network` bind
  `_Znwm` to `/usr/lib/libstdc++.so.6`.
- ctest runs 92 tests in 3.3 seconds: 50 of `kannu_core`'s client, configuration, mapping,
  room and event tests, 7 of the WebRTC engine, the 2 relay tests, skipped unless asked for, and 33 of the view
  models. All pass, five runs of the 26 room, event and engine tests in a row too. In a namespace
  with no network (`unshare -rn`) they pass once its loopback interface is up; with it down, as
  `unshare -rn` leaves it, the engine tests fail, as two engines then have no address to link on.
- Two engines in one process linked over loopback: the offer was 4610 bytes with 2 candidates,
  the answer 4443 bytes, both carried a certificate fingerprint, and each side received 22 audio
  packets within 0.6 seconds. The process loaded neither `libpulse`, `libasound`, `libpipewire`
  nor `libjack` (`/proc/self/maps`). With one digit of the fingerprint changed, in the answer and
  again in the offer, the deceived side's link failed after 50 and 0 milliseconds, never reported
  connected, and no audio packet arrived at either side.
- Every offer and answer carried the video section open both ways, its codecs in the order H.264
  (six profiles), VP8 and red, each followed by its rtx, then ulpfec, within the 32768-byte limit. An offer cut to
  its audio section was answered with audio alone.
- Three rooms over real engines and the fake group's hub, joined at the same moment so that
  offers crossed, each ended linked to both others within 0.2 seconds, and after one left the
  other two kept their link.
- The relay tests, run once at 09:22 EET over `relay.primal.net`, both passed in 9.0 seconds. In
  the chat test, 5.33 seconds, the voice room part followed: Alice joined, Bob's device saw her in
  the room, Bob joined, Alice's offer (5063 bytes) and Bob's answer (4891 bytes) crossed the relay
  and both reported the link connected within the same second, audio packets arrived at both, and
  Bob's leave reached Alice and dropped the link. Marmot did not hand Alice's device its own join
  back. The sign-in test took 3.68 seconds, as on 2026-12-09.
- `kannu_view_shots` drew 14 screens, 5 of them the voice room's: outside the room with a member
  in it, in it muted with one link connected, one connecting and one that could not connect, in
  it alone, in another chat's room, and the error of a missing microphone. Fixed after looking at
  them: the link states near black, from a palette the style does not fill, and 15 pixels of
  empty bar under the Join button, the desktop style's least height for a tool bar. qmllint
  reports nothing on the views.

On 2026-12-12, on the same desktop.

- ctest runs 94 tests, all pass.
- Both relay tests passed over a second strfry 1.1.3 that the Pi's admin account ran on the
  Pi's port 7778, with the write policy of [The Pi relay](#the-pi-relay) and its member list
  open, reached through an SSH tunnel at `ws://127.0.0.1:7778`: the chat test with the voice
  room in 3.87 seconds, the sign-in test in 1.56. The policy refused nothing, and the relay held
  kinds 0, 3, 10002, 10050, 30443, 1059 and 445.
- With the member list closed, the relay refused all 29 events of the two throwaway accounts,
  of kinds 0, 3, 10002, 10050 and 30443. Marmot reported each account's publication as retried,
  then deferred, for `transport`, and the test stopped after 61 seconds with Alice's account
  still `publishing`. Not checked: whether Marmot publishes a deferred account once its key is
  on the list.
- With the policy in the Pi's own relay and Funnel on, both relay tests passed five times out of
  five over `wss://raspi5.tailfe8ffc.ts.net`, the chat test in 8.6 to 9.2 seconds in the three
  runs that printed its time, while the member list was open for them. Through an SSH tunnel to
  the same relay at `ws://127.0.0.1:7777` the chat test failed in 8 of the 31 runs whose end was
  logged, each failure that printed its stage while waiting for Bob's chat list to preview
  his reply. In each failure Alice's message and Bob's reply carried the same second, and Marmot
  showed the reply before Alice's message in Bob's chat and kept Alice's as the preview. So
  Marmot orders a chat by whole seconds, and two messages of one second can show in either
  order, which a fast relay makes likely. The test now sends Bob's reply in the next second;
  after that both tests passed 12 runs out of 12 through the tunnel.
- Both relay tests passed six runs out of six on nostr-rs-relay 0.10.0 in rootless Docker on
  the desktop at `ws://127.0.0.1:7777`: the chat test with the voice room in 7.8 to 7.9 seconds,
  the sign-in test in 1.7 to 1.8.
- The app started for the first time, at Akira's "Yes, start it", as
  `kannu --test-relay ws://127.0.0.1:7777` on that relay, driven through its accessibility
  interface (AT-SPI) with `QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1`. The window showed the welcome
  screen. Create a new key opened the empty chat list within 8 seconds, with no dialog: the
  key went into KWallet's wallet `kdewallet` as one item of the service `app.kannu.test`, the
  data into `~/.local/share/kannu/marmot-test` (2.7 MB), and the relay received the account's
  kinds 0, 3, 10002, 10050 and 30443. Your key showed the generated name and the 63-character
  npub, read-only, with Copy. The app printed nothing and quit on SIGTERM.
- A second start the same day, at Akira's "Yes, start it", read the key back from KWallet with
  no dialog and opened the same account's chat list, Brisk Elk with the same npub. The relay was
  a new container, emptied since the first start, and in 63 seconds the app connected to it five
  times and published nothing, so the account's events, its key package among them, were not on
  it. Not checked: whether Marmot publishes them again later, or after a relay comes back
  emptied; how the window looks; a group, a chat and the voice room in the app.

Not built: a narrow layout, translations, packaging and how an installed app finds
`libmarmot_c.so` and `libkannu_webrtc.so`, sharing this device's screen and showing a shared one, the
map, a choice of microphone and speaker, the voice room's log in the app, the test in which an
account of the Linux library chats with the Mac app, and the one in which a Linux device and the
Mac link in a voice room. Not checked: the app's microphone and speakers, and its main account
outside the test relay; that the link to the Mac works with its DTLS key
exchange, see the WebRTC row above; whether WebRTC decodes pictures that arrive on the video
section with nothing to draw them; the dialogs opened inside the window, whose views the pictures
show alone; keyboard use and screen readers.

## Big files

Akira, 2026-12-10, in another session, about sending a file to a contact: "no i mean sending big
files like gigabytes of worth like croc does". Then "b, iroh", when asked whether Kannu moves big
files between two devices over iroh or over WebRTC as calls do. Nothing of it is built. It is
built after the guest rooms, see [Order of work](#order-of-work).

- One member sends a file of gigabytes to another member while both are online, as croc does.
- The offer is a custom event in the group, so the group's encryption vouches for its sender:
  the sender's iroh endpoint id, the file names, their sizes and their hash.
- The file then streams over an iroh connection, which is QUIC, between the two devices: direct
  where hole punching works and through an iroh relay where it does not [26]. iroh-blobs checks
  what arrives against a BLAKE3 hash and resumes an interrupted download, and the connection is
  encrypted with TLS, by the README of sendme, the tool its makers built on it [27].
- Small files are a separate matter. MarmotKit's `uploadMediaFiles` and Marmot C's
  `marmot_upload_media_files` encrypt a file, upload it to a Blossom media server and send the
  message that points to it. Which media server Kannu names is open, see [Open](#open).

Why not the other ways, with figures read on 2026-12-10 in the session Akira decided in and not
checked again for these notes:

| Way | What speaks against it |
| --- | --- |
| A WebRTC data channel on the link a call makes | In a thread of June 2026, Chrome's data channels did over 500 Mbit/s between two machines on one network but at best 6.8 MiB/s with a delay of 20 ms, four connections in parallel included, where QUIC in Rust did about ten times that. A reply there puts it down to SCTP's congestion control [30]. Kannu's own data channel speed is not measured |
| Nostr relays | A croc built on relays alone in that session measured about 0.9 MB/s, 20 MB in 23 seconds over five public relays, which already limited its rate. A GiB is 32,768 events of 32 KiB |
| A media server | Primal's web app caps an upload at 100 MB, and at 1 GB with Premium, and Primal's terms give a free account media files that are images and videos [32] |

For scale, croc itself settled around 54 MB/s with files of 5 to 10 GB over the internet in one
write-up of 2023 [31].

What iroh offers, read the same day:

- iroh v1.6.0 of 2026-12-02: QUIC, hole punching and fallback relays [26].
- iroh-blobs v0.104.1, with 0.105.0 on its main branch, so not at 1.0 [27].
- iroh-ffi v1.2.0 has bindings for Swift, Kotlin, Python and Node, none for C or C++, and leaves
  iroh-blobs out of its scope [28].
- The public relays of iroh's makers are free, limited in rate, carry no uptime guarantee and are
  meant for development and testing. For production their page offers paid shared relays,
  dedicated relays, or running the relay program oneself [29].

Proposed by Claude, not decided: one small Rust crate with a C interface over iroh and
iroh-blobs, which the Swift app and the Linux app in C++ both call.

Not checked: the licences of iroh and iroh-blobs against the rule that a dependency allows App
Store distribution, what the crate adds to each app's size, and how a transfer behaves when the
iPhone app goes to the background.

## Guest rooms

Akira, 2026-12-08: "can we make it so that we can just give cs random players a link and they
can join a temporary channel for only during the match and they can join from browser?" The
players are strangers a Counter-Strike match puts on the group's team. Nothing of it is built.

Decided:

- Links are direct, as in the group's room, with no relay server for the sound. Akira,
  2026-12-08: "Yes, direct is fine", when asked "May random players in a guest room see your IP
  address?". So every person in a guest room sees the address of every other, and a stranger
  who has an address can flood that connection. A guest room and a group's room also share the
  open item on devices that cannot reach each other directly, see
  [Not built](#not-built).

Planned, Claude's proposal, not yet put to Akira part by part:

| Part | Plan | Not checked |
| --- | --- | --- |
| Room | A voice room of its own, outside every Marmot group. A guest gets no chat, no map and no key of the group | Whether the group's members join it from their app or from the page |
| Link | It carries a random secret after its `#`, which a browser sends to no server | |
| Page | A static web page that uses the browser's own WebRTC, with no account | Where it is served from; whether "no flutter. native only" allows a web page, which uses the browser's own toolkit and wraps none |
| Signalling | Through a Nostr relay under keys made for the room, every event encrypted with the link's secret, carrying what the voice room's offer and answer carry | The event kinds and the encryption; a TypeScript library for Marmot was not looked for and is not needed for this plan |
| End | The room ends when its maker closes it or after a set time. Kannu cannot see when a match ends | Which of the two, and the time |
| Guests | Whoever holds the link joins while the room lives, so its maker can mute and remove a guest | How removing holds against a guest who still has the secret |
| Talking | A guest talks on an open microphone or voice activation: a browser tab gets no key presses while the game has the keyboard | Not tested in a browser |

It is built once the Linux app has its voice room: Akira, 2026-12-08, "After Linux voice", when
asked whether then or as a page of its own right away. Until the group talks in Kannu on Linux,
the page alone would be a voice chat on an open microphone.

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

Sending big files is built after the guest rooms: Akira, 2026-12-10, in another session, "Yes,
after guest rooms", when asked "Should Kannu build big file sending after the guest rooms?". The
guest rooms are built once the Linux app has its voice room, see [Guest rooms](#guest-rooms).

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

- When the Pi relay replaces `relay.primal.net` in `defaultRelays`, and whether a public relay
  stays beside it. Akira picked the Pi on 2026-12-12, see [The Pi relay](#the-pi-relay), and the
  relay test passed on it alone the same day. As the default, it would refuse a new account until
  its npub is on the member list, and the relay tests would need the list opened for them. On 2026-12-08 `relay.primal.net` took
  events so slowly that the voice room could not link two devices, see
  [What the tests showed](#what-the-tests-showed).
- Which media server pictures and small files go to. MarmotKit and Marmot C send them as
  encrypted Blossom attachments, and with no media server named a new group is text only [2].
  Big files go another way, see [Big files](#big-files).
- For big files: which iroh relay Kannu uses where two devices cannot reach each other
  directly, which could sit beside the Nostr relay Akira may host; Rust in each platform's
  build, for the crate Claude proposes; and the speed on Kannu's own devices, which nobody
  has measured.
- What chose the whole display on 2026-12-10, when the picker closed with it chosen though
  nobody clicked, and why pictures of the whole display then stopped arriving for 42 seconds,
  see [Screen sharing](#screen-sharing). A test the same day ruled out the picker closing by
  itself, Return, Space and a moving pointer, and did not make it happen again. The picker
  keeps offering the display, so the risk of a pick nobody made stays.
- Whether an account publishes its events again to a relay that lost them, such as the Pi's after
  a restore: the Linux app's second start on 2026-12-12 published nothing to an emptied relay in
  63 seconds, see [What the Linux tests showed](#what-the-linux-tests-showed).
- Two messages of one second can show in either order, and the chat list can preview the older
  one, as Marmot orders a chat by whole seconds, see
  [What the Linux tests showed](#what-the-linux-tests-showed). Not checked: whether MarmotKit
  orders the same on the Mac, and which order the chat view should show.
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
- Whether Linux and Windows share code under their own toolkits. `kannu_core` uses no Qt, so a
  Windows app could take it, given a Marmot C built for Windows.
- How an installed Linux app finds `libmarmot_c.so`, which has no SONAME, or whether it links
  Marmot C's static library of 687 MB instead.
- What `libwebrtc.a` brings into the Linux app's licence. Its `LICENSE.md` lists FFmpeg,
  OpenH264, libvpx, libaom, dav1d, BoringSSL and others, and the FFmpeg part opens with the text
  of the GPL version 2. Not checked: which licence covers the FFmpeg code that the H.264 decoder
  links, and what follows for the Linux app and for a store release.
- The Windows app: its toolkit, and which machine it is built and tested on. MDK's releases
  0.21.0 to 0.23.0-rc.1 hold nothing built for Windows: MarmotKit is for Swift and Kotlin, and
  Marmot C is one archive for Linux on x86_64, with `libmarmot_c.so`, `libmarmot_c.a` and
  `marmot.h` (read on 2026-12-08) [15]. Marmot C is a C interface over the same runtime as
  MarmotKit, by its guide [3]. It has every call Kannu makes, see
  [Marmot C against MarmotKit](#marmot-c-against-marmotkit). Not checked: whether MDK builds
  for Windows from its source. The group plays Counter-Strike 2 on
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
3. https://github.com/marmot-protocol/mdk/blob/marmotc-v0.21.0/crates/marmot-c/README.md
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
17. https://github.com/livekit/rust-sdks/blob/webrtc-a6e4448/webrtc-sys/libwebrtc/.gclient
18. https://github.com/webrtc-sdk/webrtc-build/blob/53945b3410b403cdcd1a96cd691102932d94fae6/VERSION
19. https://github.com/webrtc-sdk/webrtc/compare/a6e44487fb...45da21b2e48019b9b7c4ef158e73aad7cfb7793e
20. https://github.com/livekit/rust-sdks/blob/webrtc-a6e4448/webrtc-sys/libwebrtc/build_linux.sh
21. https://github.com/marmot-protocol/mdk/blob/marmotc-v0.21.0/crates/marmot-account/Cargo.toml
22. https://github.com/marmot-protocol/mdk/blob/marmotc-v0.21.0/crates/marmot-app/src/sqlcipher.rs
23. https://github.com/scsibug/nostr-rs-relay
24. https://github.com/marmot-protocol/mdk/blob/marmotkit-v0.21.0/crates/transport-nostr/src/safety.rs
25. https://invent.kde.org/plasma/plasma-integration/-/blob/v6.8.4/qt6/src/platformtheme/kdeplatformtheme.cpp
26. https://github.com/n0-computer/iroh
27. https://github.com/n0-computer/sendme
28. https://github.com/n0-computer/iroh-ffi
29. https://docs.iroh.computer/concepts/relays
30. https://groups.google.com/g/discuss-webrtc/c/NCZLRRMmb1s/m/3W7D36n0AwAJ
31. https://www.jeffgeerling.com/blog/2023/my-own-magic-wormhole-relay-zippier-transfers/
32. https://primal.net/terms
33. https://github.com/marmot-protocol/marmot/blob/5befe84/transports/nostr.md
34. https://tailscale.com/kb/1223/funnel
