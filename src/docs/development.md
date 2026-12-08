# Development

What a person does by hand once. The commands that generate the project, build and test are in
[src/CLAUDE.md](../CLAUDE.md) and need none of this.

## Tools

- A Mac with Apple silicon. MarmotKit publishes its Mac binary for Apple silicon only.
- Xcode 27. The app is built with Xcode 27.2; its deployment targets are iOS 18.0 and macOS 15.0.
- About 6 GB of free disk and a connection for 1.4 GB: the first test run and the first Xcode
  build each download the WebRTC framework.
- XcodeGen and xcbeautify, from Homebrew:

  ```bash
  brew install xcodegen xcbeautify
  ```

## Signing

The app is signed with Akira's own developer team, the one Mismeet uses (Akira, 2026-12-05: "Done,
yes own team", to whether Kannu is signed with their own team as Mismeet is). Put the team
identifier and the iPhone's identifier where the build commands read them; both files are
git-ignored:

```bash
printf '%s\n' "TEAM_ID_HERE" > src/apple/.team-id && \
  printf '%s\n' "DEVICE_ID_HERE" > src/apple/.device-id
```

`xcrun devicectl list devices` prints the iPhone's identifier.

- The Mac app signs with the Apple Development certificate in the login keychain. The signed build
  and install commands are in [src/CLAUDE.md](../CLAUDE.md).
- The iPhone app signs through the team's App Store Connect key, the one Mismeet uses (Akira,
  2026-12-05: "Yes, use the key"): Xcode has no Apple Account signed in. `src/apple/.asc-key`,
  git-ignored, holds the key file's path and the issuer id, as Mismeet's `ios/.asc-key` does.
- On the Mac, MarmotKit keeps each account's key in the login keychain, where one item under the
  service `app.kannu` was on 2026-12-08. Not checked: whether a signed build reads a key back
  after a rebuild without a password dialog.

## Permissions

The first time a device joins a voice room, the system asks whether Kannu may use the
microphone, and on the iPhone also whether it may reach devices on the local network. Allow
both, once per device: without the microphone Kannu does not join, and without the local
network two devices on the same Wi-Fi cannot link. Not checked: whether the Mac asks for the
local network too.

To share a screen, a person picks a display, an app or a window in the system's own picker on the
Mac. Not checked: whether macOS also asks for the Screen Recording permission the first time.
