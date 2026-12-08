# Installing Kannu

What installing Kannu puts where on a Mac and an iPhone, what it changes and how each part comes
out again. A coding agent such as Claude Code can install or remove it from this page, in a clone
of this repository. There is no release yet: the apps are built from the clone and installed with
the commands in [src/CLAUDE.md](CLAUDE.md), signed as [src/docs/development.md](docs/development.md)
sets up. Paths in the clone are given from its root.

## What goes where

| What | Where | From |
| --- | --- | --- |
| The Mac app | `/Applications/Kannu.app`, bundle identifier `app.kannu.mac`, 136 MB with the WebRTC framework inside | the signed Mac build, `src/apple/build/Build/Products/Debug/Kannu.app`, copied with `ditto` |
| The iPhone app | the iPhone, bundle identifier `app.kannu.ios` | the signed iPhone build, `src/apple/build/Build/Products/Debug-iphoneos/Kannu.app`, installed with `xcrun devicectl` |
| The signing setup | `src/apple/.team-id`, `src/apple/.device-id` and `src/apple/.asc-key`, git-ignored | written by hand, as `src/docs/development.md` says |
| The build | `src/apple/Kannu.xcodeproj`, `src/apple/build` and `src/apple/KannuCore/.build`, git-ignored, about 10 GB together after the builds and tests in `src/CLAUDE.md` | XcodeGen, Xcode and `swift test` |
| Downloaded frameworks | `~/Library/Caches/org.swift.swiftpm/artifacts`, one file per archive: WebRTC 687 MB, MarmotKit for iPhone 81 MB and for Mac 41 MB | Swift Package Manager, at the first resolve |

## What the Mac app keeps

The Mac app runs in the macOS sandbox, so it writes its files only inside its container,
`~/Library/Containers/app.kannu.mac`, which macOS makes for it. By the code, the container
holds:

- `Data/Library/Application Support/Kannu/marmot`: MarmotKit's databases, kept out of backups.
  The keys that encrypt them stay on the Mac.
- `Data/Library/Caches/voice.log`: what the voice room sent and received, written by debug builds
  only. The same lines go to the system log under the subsystem `app.kannu`, where macOS drops
  old entries by itself.

Not checked: what the container holds. It was not listed, so that macOS would put no permission
question on the screen.

Each account's key is a password item in the login keychain under the service `app.kannu`, which
MarmotKit writes.

The first time the Mac joins a voice room, macOS asks whether Kannu may use the microphone and
keeps the answer. Not checked: where macOS keeps it, since its privacy database could not be read
here, and whether macOS asks about the local network or screen recording too.

## What the iPhone app keeps

From the code, not checked on the phone:

- The app's container holds MarmotKit's databases under `Library/Application Support/Kannu/marmot`,
  kept out of backups, and in debug builds `Library/Caches/voice.log`.
- Each account's key is in the iPhone's keychain under the service
  `app.kannu.after-first-unlock-v1`, readable after the first unlock and only on that iPhone, as
  MarmotKit 0.21.0 writes it.
- The iPhone asks whether Kannu may use the microphone and reach devices on the local network the
  first time it joins a voice room, and keeps both answers.

## Removing it

None of this was run on the Mac or the iPhone this page was written on. An account whose key is
saved nowhere else is gone for good once its keychain item is deleted.

On the Mac:

- Quit Kannu and delete `/Applications/Kannu.app`.
- Delete the container `~/Library/Containers/app.kannu.mac`. Not checked: whether macOS deletes
  it with the app.
- Delete the keychain items, one per account. Each run deletes one and fails once none is left:

  ```bash
  security delete-generic-password -s app.kannu
  ```

- Make macOS forget the microphone answer:

  ```bash
  tccutil reset Microphone app.kannu.mac
  ```

On the iPhone, delete the app from the home screen, or from the clone's root while the phone is
connected and unlocked:

```bash
xcrun devicectl device uninstall app \
  --device "$(cat src/apple/.device-id)" app.kannu.ios
```

Not checked: whether iOS deletes the app's keychain items with it.

In the clone, delete `src/apple/Kannu.xcodeproj`, `src/apple/build` and
`src/apple/KannuCore/.build`, or the whole clone, which takes the signing setup with it. The
downloaded frameworks in `~/Library/Caches/org.swift.swiftpm/artifacts` are the files whose
names hold `livekit_webrtc_xcframework` and `marmotkit`. Swift Package Manager downloads them
again when a build needs them.
