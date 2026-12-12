# Kannu

One private space for a small group: encrypted chat on Marmot, a voice room, screen sharing and a
live map. [src/docs/design.md](docs/design.md) holds every decision with its source and is read
before any work here: a decision changes there first, then in the code.

## Layout

The root holds only `README.md` and the licences, so GitHub shows the README first. Everything
else goes under `src/`, `.gitignore`, build output and local keys included. Paths here and in the
docs are given from the root.

- `LICENSE`, `LICENSE-APP-STORE-EXCEPTION` and `LICENSE-PROSE`: the licence texts, see
  [Rules](#rules).
- `src/CLAUDE.md`: this file. `src/installing.md`: what installing Kannu puts where and how each
  part comes out again.
- `src/docs/`: `design.md`, the decisions, the order of work and what is still open;
  `development.md`, what a person sets up once.
- `src/assets/`: the README's banner, the repository's social preview card and
  `make-images.swift`, which draws both.
- `src/apple/`: the Swift and SwiftUI app for Mac and iPhone. Chat, the voice room and screen
  sharing from the Mac are built; the map is not.
  - `project.yml`: the XcodeGen spec. `Kannu.xcodeproj` is generated from it, git-ignored and
    never edited.
  - `Kannu/`: the app target, SwiftUI views only, one set for both platforms. Every text a person
    reads is in `Localizable.xcstrings`, and the texts of the system's permission questions in
    `InfoPlist.xcstrings`. `Kannu-macOS.entitlements` is the Mac sandbox, `Kannu-iOS.plist` the
    Info.plist keys Xcode cannot generate from `project.yml`.
  - `KannuCore/`: a local Swift package with everything that is not a view. `Client/` holds
    `KannuClient`, the one object that talks to MarmotKit, behind the `ChatService` protocol;
    `Calls/` the voice room's events, `WebRTCCallEngine`, the one file that imports WebRTC,
    behind the `CallEngine` protocol, and `SystemScreenSource`, the Mac's screen capture, behind
    `ScreenSource`; `Models/` what the views show; `ViewModels/` one model per
    screen, `VoiceRoomModel` with the room's rules among them. Its tests need no host app and
    open no window.
  - `KannuCore/Sources/MarmotKit/`: MarmotKit's generated Swift, its privacy manifest and MDK's
    MIT licence, copied from a MarmotKit release. Never edited by hand: `scripts/sync-marmotkit.sh`
    replaces them.
  - `scripts/`: `draw-icon.swift` draws the app icon, `sync-marmotkit.sh` moves to another
    MarmotKit release.
- `src/linux/`: the C++ app for Linux on Qt 6, built with CMake. Chat and the voice room are
  built: the library, the view models and the views. The app was first started on 2026-12-12, on
  the test relay.
  - `CMakeLists.txt`: the build. It downloads Marmot C and WebRTC into `src/linux/build/deps` and
    checks each archive against the SHA-256 it names.
  - `webrtc/`: `libkannu_webrtc.so`, a CMake project of its own built with clang, which seals
    WebRTC behind the C functions of `include/kannu_webrtc.h`; `src/` the engine and the silent
    audio device the tests use.
  - `core/`: `kannu_core`, everything that is not a view. `include/kannu/` holds the models,
    `ChatService` and `KannuClient`, the one class that calls Marmot C, `CallEngine` and
    `WebRTCCallEngine`, the one class that calls `libkannu_webrtc.so`, `CallSignal` and
    `VoiceRoom` with the room's rules; `src/mapping.cpp` turns Marmot C's records into the models;
    `testing/` the fake `ChatService` and the fake `CallEngine` that the tests and the pictures
    use; `tests/` the GoogleTest tests, `relay_tests.cpp` among them.
  - `models/`: `kannu_models`, the QML module `Kannu.Models`, one QObject view model per screen
    over `ChatService`, giving typed values only, `VoiceRoomModel` among them. `tests/` holds the
    model tests and `view_shots.cpp`.
  - `views/`: `kannu_views`, the QML module `Kannu.Views`. `Texts.qml` holds the words for every
    typed value; `Main.qml` is the window.
  - `app/`: `main.cpp` of the `kannu` executable, which wires in the real `KannuClient` and
    `WebRTCCallEngine`.
- `src/android/`: the Kotlin and Compose app. Not built yet.

## Building and testing the Apple app

What a person sets up once, signing above all, is in
[src/docs/development.md](docs/development.md). The commands below need none of it. All run from
the repository root.

Generate the project after cloning and after every edit to `src/apple/project.yml`:

```bash
xcodegen generate --spec src/apple/project.yml
```

Build the Mac app, unsigned:

```bash
set -o pipefail && xcodebuild -project src/apple/Kannu.xcodeproj \
  -scheme Kannu-macOS -destination 'platform=macOS,arch=arm64' \
  -derivedDataPath src/apple/build CODE_SIGNING_ALLOWED=NO build | xcbeautify
```

Build the Mac app signed and install it. `src/apple/.team-id` comes from
`src/docs/development.md`. Quit a running Kannu first:

```bash
set -o pipefail && xcodebuild -project src/apple/Kannu.xcodeproj \
  -scheme Kannu-macOS -destination 'platform=macOS,arch=arm64' \
  -derivedDataPath src/apple/build -allowProvisioningUpdates \
  DEVELOPMENT_TEAM="$(cat src/apple/.team-id)" build | xcbeautify
```

```bash
ditto src/apple/build/Build/Products/Debug/Kannu.app /Applications/Kannu.app
```

Build the iPhone app signed and install it on the iPhone in `src/apple/.device-id`.
`src/apple/.asc-key` names the team's App Store Connect key file on its first line and the issuer
id on its second:

```bash
p8="$(sed -n 1p src/apple/.asc-key)" && p8="${p8/#\~/$HOME}" && \
  set -o pipefail && \
  xcodebuild -project src/apple/Kannu.xcodeproj -scheme Kannu-iOS \
  -destination "platform=iOS,id=$(cat src/apple/.device-id)" \
  -derivedDataPath src/apple/build -allowProvisioningUpdates \
  -authenticationKeyPath "$p8" \
  -authenticationKeyID "$(basename "$p8" .p8 | sed 's/^AuthKey_//')" \
  -authenticationKeyIssuerID "$(sed -n 2p src/apple/.asc-key)" \
  DEVELOPMENT_TEAM="$(cat src/apple/.team-id)" build | xcbeautify
```

```bash
xcrun devicectl device install app --device "$(cat src/apple/.device-id)" \
  src/apple/build/Build/Products/Debug-iphoneos/Kannu.app
```

Build the iPhone app for the simulator (`xcrun simctl list devices available` lists them):

```bash
set -o pipefail && xcodebuild -project src/apple/Kannu.xcodeproj \
  -scheme Kannu-iOS -destination 'platform=iOS Simulator,name=iPhone 17' \
  -derivedDataPath src/apple/build CODE_SIGNING_ALLOWED=NO build | xcbeautify
```

That build shows that the app compiles, but it cannot hold an account: unsigned, it has no
keychain, and creating a key fails with "A required entitlement is not present". To use the app in
the simulator, build it signed to run locally, which needs no account and no profile:

```bash
set -o pipefail && xcodebuild -project src/apple/Kannu.xcodeproj \
  -scheme Kannu-iOS -destination 'platform=iOS Simulator,name=iPhone 17' \
  -derivedDataPath src/apple/build \
  DEVELOPMENT_TEAM="$(cat src/apple/.team-id)" build | xcbeautify
```

Unit tests, the verify command. They run on the Mac, use no network and no keychain:

```bash
swift test --package-path src/apple/KannuCore
```

The same tests on the iPhone simulator. The simulator boots without a window and shuts down after:

```bash
set -o pipefail && xcodebuild -project src/apple/Kannu.xcodeproj \
  -scheme Kannu-iOS -destination 'platform=iOS Simulator,name=iPhone 17' \
  -derivedDataPath src/apple/build CODE_SIGNING_ALLOWED=NO test | xcbeautify
```

The relay tests create throwaway accounts on the public relays in
`KannuConfiguration.defaultRelays`, chat between two of them, link the two in the group's voice
room and sign one in a second time. They run only with `KANNU_RELAY_TESTS=1`:

```bash
KANNU_RELAY_TESTS=1 swift test --package-path src/apple/KannuCore \
  --filter RelayIntegrationTests
```

A relay joins `defaultRelays` only after this test passed on it alone: most public relays do not
carry an invitation, and `src/docs/design.md` lists the ones tried. To try relays, name them in
`KANNU_TEST_RELAYS`, separated by commas:

```bash
KANNU_RELAY_TESTS=1 KANNU_TEST_RELAYS=wss://relay.primal.net \
  swift test --package-path src/apple/KannuCore \
  --filter RelayIntegrationTests/twoAccountsChatInAGroup
```

The same tests run against a relay on the Mac itself, which no public relay's slow day stops:
nostr-rs-relay in a Docker container, reachable only from the Mac. Create it once:

```bash
docker run -d --name kannu-test-relay -p 127.0.0.1:7777:8080 \
  scsibug/nostr-rs-relay
```

Start it and run the tests. MarmotKit takes `ws://` only at 127.0.0.1 or localhost, where the
tests set `KannuConfiguration.allowsLoopbackRelays`; `src/docs/design.md` has the rule:

```bash
docker start kannu-test-relay && sleep 4 && \
  KANNU_RELAY_TESTS=1 KANNU_TEST_RELAYS=ws://127.0.0.1:7777 \
  swift test --package-path src/apple/KannuCore \
  --filter RelayIntegrationTests
```

A debug build of either app uses that relay alone when it is started with `-KannuTestRelay`,
and keeps the accounts it makes there apart from the app's normal ones. In a booted simulator:

```bash
xcrun simctl launch booted app.kannu.ios -KannuTestRelay ws://127.0.0.1:7777
```

The Mac app the same way. It opens a window:

```bash
open -n /Applications/Kannu.app --args -KannuTestRelay ws://127.0.0.1:7777
```

A voice room with the simulator's app needs macOS's microphone question for the simulator
answered first. Left unanswered, the simulator's app is ended 10 seconds after it joins, which
puts a crash report on the screen. In a test that shares the screen, choose Kannu's own window
with the picker's button for it right after the picker comes up: on 2026-12-10 the picker closed
with the whole display chosen 8 seconds after it came up, though nobody clicked.

The relay tests run on a simulator too, which gets its environment through `TEST_RUNNER_`:

```bash
set -o pipefail && TEST_RUNNER_KANNU_RELAY_TESTS=1 \
  TEST_RUNNER_KANNU_TEST_RELAYS=ws://127.0.0.1:7777 \
  xcodebuild -project src/apple/Kannu.xcodeproj -scheme Kannu-iOS \
  -destination 'platform=iOS Simulator,name=iPhone 17' \
  -derivedDataPath src/apple/build CODE_SIGNING_ALLOWED=NO test \
  -only-testing:KannuCoreTests/RelayIntegrationTests | xcbeautify
```

Stop the relay afterwards:

```bash
docker stop kannu-test-relay
```

- Always pass `-derivedDataPath src/apple/build`, so the paths below stay valid.
- A debug build logs what its voice room sent, received and dropped, what MarmotKit answered
  each send, and each group's joins, epoch changes and faults, through `CallLog`. On the Mac
  the lines are in the system log:

  ```bash
  /usr/bin/log show --last 10m --predicate 'subsystem == "app.kannu"' \
    --style compact
  ```

  On the iPhone they are in a file, fetched while the phone is unlocked:

  ```bash
  xcrun devicectl device copy from --device "$(cat src/apple/.device-id)" \
    --domain-type appDataContainer --domain-identifier app.kannu.ios \
    --source Library/Caches/voice.log --destination src/apple/build/voice.log
  ```
- The simulator and the Mac do not show every fault of an iPhone: the storage root under `/var`,
  a link there, failed only on the phone. A change to where the app keeps its files, to the
  keychain or to signing is checked on the iPhone before it is called working.
- Never launch the app or run its tests in a way that opens a window. View models are tested in
  `KannuCore` against `FakeChatService`; a view holds no logic worth a test.
- Every test passes `KannuClient` a `MemorySecretStore`. Without one MarmotKit uses the keychain,
  and on the Mac that puts a password dialog on the screen for an unsigned build.
- Every test passes `WebRTCCallEngine` the options `audio: .silent`, `loopbackOnly: true`, no
  STUN server and as `screen` nil or a `GeneratedScreenSource`, as `WebRTCCallEngineTests.options`
  does. With the default options a test opens the microphone, which asks for permission where
  none is given yet, tells a STUN server the machine's address, and on the Mac brings up the
  system's screen sharing picker.
- The first resolve after a clone, and again the first Xcode build, downloads the WebRTC
  framework: 687 MB each, 2.1 GB unpacked, into `src/apple/KannuCore/.build` and
  `src/apple/build`.
- After a change to a text in a view, build the Mac app, then bring the string catalog up to date:

  ```bash
  xcrun xcstringstool sync src/apple/Kannu/Localizable.xcstrings --stringsdata \
    src/apple/build/Build/Intermediates.noindex/Kannu.build/Debug/Kannu-macOS.build/Objects-normal/arm64/*.stringsdata
  ```

- Text a person reads is written in the views, as a `Text`, a `LocalizedStringKey` or a label, so
  the catalog picks it up. `KannuCore` returns typed values, never sentences.
- The icon is drawn by a script. Change the script, then run it:

  ```bash
  swift src/apple/scripts/draw-icon.swift
  ```

- The README's banner and the social preview card are drawn from the icon by a script too. Run
  it after the icon, the name or the description changes. GitHub shows the card from its own
  copy, uploaded in the repository's settings:

  ```bash
  swift src/assets/make-images.swift
  ```

- MarmotKit's binaries for iPhone and Mac, its generated Swift, its privacy manifest and MDK's
  licence come from one release. Move all five together:

  ```bash
  src/apple/scripts/sync-marmotkit.sh 0.21.0
  ```

  Read MarmotKit's guides at the tag of that release, never on `master`.
- Group events have one way in and one way out: `ChatService.groupEvents()` and
  `ChatService.sendGroupEvent`. The voice room's events and location updates go through them.
  The chat view skips every event kind it does not draw.
- The voice room's event kinds, fields and rules, and the rules of screen sharing, are a spec in
  `src/docs/design.md` that Linux, Windows and Android implement too. Change it there first, then in
  `CallSignal`, `VoiceRoomModel` and `WebRTCCallEngine`, and on Linux in `CallSignal`, `VoiceRoom`
  and `webrtc/src/call_engine.cc`.
- WebRTC is pinned in `src/apple/KannuCore/Package.swift` by version and checksum. To move it, take
  both from the `Package.swift` of the new release of `livekit/webrtc-xcframework`.

## Building and testing the Linux app

It needs `cmake`, `ninja`, `gcc`, `clang`, `gtest`, `qt6-base` and `qt6-declarative` from
pacman, and on KDE Plasma `qqc2-desktop-style` for the desktop's own style; clang builds only
`libkannu_webrtc.so`. The commands run from the repository root. Configure once; the first time
downloads Marmot C 0.21.0, 233 MB, and WebRTC, 156 MB, 520 MB of headers unpacked. Add
`-DKANNU_BUILD_APP=OFF` to build the library and its tests without Qt:

```bash
cmake -S src/linux -B src/linux/build -G Ninja
```

Build:

```bash
cmake --build src/linux/build
```

Unit tests of the library and the view models, the verify command. They open no window,
keyring, microphone or network:

```bash
ctest --test-dir src/linux/build
```

The voice room's tests alone: its rules against the fake engine, its events, and real WebRTC
engines linking inside the test process over loopback:

```bash
ctest --test-dir src/linux/build -R 'VoiceRoom|CallSignal|WebRTCCallEngine'
```

What the sealed WebRTC library exports, which is the `kannu_call_*` functions and nothing else:

```bash
nm -D --defined-only src/linux/build/kannu_webrtc/libkannu_webrtc.so
```

The relay test makes two throwaway accounts on the relays in `Configuration::defaultRelays()`,
keeps their keys in memory, chats between them in a group and links the two in the group's voice
room, with engines that use the silent device and loopback addresses. It runs only with
`KANNU_RELAY_TESTS=1`, and `KANNU_TEST_RELAYS` names other relays, separated by commas:

```bash
KANNU_RELAY_TESTS=1 ctest --test-dir src/linux/build -R RelayIntegration -V
```

A relay on this machine is taken as `ws://` at 127.0.0.1 or localhost, where the test turns on
`Configuration::allowsLoopbackRelays`; `src/docs/design.md` has the rule. The test relay is
nostr-rs-relay in a container of rootless Docker, which
[src/docs/development.md](docs/development.md) sets up, reachable only from this machine. Start
it and run the tests:

```bash
docker run -d --rm --init --name kannu-test-relay \
  -p 127.0.0.1:7777:8080 scsibug/nostr-rs-relay && sleep 4 && \
  KANNU_RELAY_TESTS=1 KANNU_TEST_RELAYS=ws://127.0.0.1:7777 \
  ctest --test-dir src/linux/build -R RelayIntegration -V
```

Remove it afterwards, with the throwaway accounts it holds:

```bash
docker rm -f kannu-test-relay
```

A relay on another machine is reached that way through an SSH tunnel, such as one to the Pi's
relay, left running while the test runs. The Pi's relay stores only what its member list lets
in, see [The Pi relay](docs/design.md#the-pi-relay):

```bash
ssh -N -L 7777:127.0.0.1:7777 raspi5
```

```bash
KANNU_RELAY_TESTS=1 KANNU_TEST_RELAYS=ws://127.0.0.1:7777 \
  ctest --test-dir src/linux/build -R RelayIntegration -V
```

Check the QML views:

```bash
cmake --build src/linux/build --target kannu_views_qmllint
```

Draw every screen over the fake service with sample data, offscreen, as PNGs in
`src/linux/build/view-shots`. It uses the style Plasma gives the app, `org.kde.desktop`; set
`QT_QUICK_CONTROLS_STYLE` to see another, such as Fusion:

```bash
src/linux/build/kannu_view_shots src/linux/build/view-shots
```

Start the app. It opens a window, keeps account keys in the desktop's keyring and its data under
`~/.local/share/kannu/marmot`, and a join of a voice room opens the microphone, so a session
starts it only when asked to:

```bash
src/linux/build/kannu
```

A build configured without `-DCMAKE_BUILD_TYPE=Release`, as above, uses one relay alone when
started with `--test-relay`, and keeps the accounts it makes there under
`~/.local/share/kannu/marmot-test` and the keyring service `app.kannu.test`, apart from the
app's normal ones. It opens a window too:

```bash
src/linux/build/kannu --test-relay ws://127.0.0.1:7777
```

- Run the tests through ctest: it points the session bus at a socket that does not exist, so a
  test that reached for the keyring would fail instead of touching it, and sets
  `QT_QPA_PLATFORM=offscreen` for the model tests. Every test passes `KannuClient` a
  `MemorySecretStore` as well.
- Every test passes `WebRTCCallEngine` options with `audio` set to `silent`, `loopbackOnly` true
  and `stunServers` empty, as `testOptions()` in `webrtc_call_engine_tests.cpp` does. With the
  defaults a test opens the microphone and the speakers and tells a STUN server the machine's
  address. A test of the room's rules uses the fake engine. The engine tests need the loopback
  interface up: inside `unshare -rn` run `ip link set lo up` first.
- The views hold no logic beyond bindings and calls into the view models, and every text a person
  reads goes through `qsTr`. Text other people wrote is shown with `textFormat: Text.PlainText`.
- Marmot C is pinned in `src/linux/CMakeLists.txt` by version and checksum, both from its
  release. It moves together with MarmotKit, to the same MDK release.
- `KannuClient::setLog` receives what Marmot answered each group event sent, each group's joins
  and state changes, and Marmot's faults. The relay test prints them.
- WebRTC is pinned in `src/linux/CMakeLists.txt` by LiveKit's release and the SHA-256 GitHub
  lists for `webrtc-linux-x64-release.zip`. It links only into `libkannu_webrtc.so`, which hides
  every symbol but its C functions, so WebRTC's libc++ never meets the system's libstdc++ that Qt
  and the app use. Only C types cross `kannu_webrtc.h`. `src/docs/design.md`, under The Linux
  build, says why.

## Rules

- Native only: "no flutter. native only" (Akira, 2026-12-05). Each platform's app uses that
  platform's own toolkit. No cross-platform UI toolkit, no web view shell.
- Chat, groups and identity come from MDK's MarmotKit, the same version on every platform. Voice
  and screen sharing run device to device on WebRTC, with no call server.
- Nothing leaves a device unencrypted for anyone but the group: messages, call signalling and
  locations all travel inside the Marmot group, and a call's sound over links whose certificates
  the group vouched for.
- The app's name is Kannu. The folder, the repository and identifiers are lowercase `kannu`.
- The code is AGPL-3.0-or-later with the app store exception in `LICENSE-APP-STORE-EXCEPTION`,
  everything else CC BY-SA 4.0. A dependency comes under a licence that allows App Store
  distribution, such as MIT, Apache-2.0, BSD or MPL-2.0: a GPL, LGPL or AGPL dependency without
  an equivalent exception would block the iPhone app's release.
