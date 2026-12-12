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

## Docker on Linux

The Linux relay test runs its local relay in rootless Docker, whose daemon runs as the user. The
`docker` group would do without it, but the Arch wiki calls its members root equivalent [1]. Set
up on Akira's CachyOS desktop on 2026-12-12, at their "a, rootless Docker".

1. Docker, RootlessKit and slirp4netns from Arch's repositories:

   ```bash
   sudo pacman -S --needed docker rootlesskit slirp4netns
   ```

2. The user units from the AUR package docker-rootless-extras [2], built from its git clone:

   ```bash
   git clone https://aur.archlinux.org/docker-rootless-extras.git \
     ~/docker-rootless-extras && (cd ~/docker-rootless-extras && makepkg -si)
   ```

3. Check that `/etc/subuid` and `/etc/subgid` give the user a range. Each prints a line such as
   `akira:100000:65536`, which `useradd` writes on Arch:

   ```bash
   grep "^$USER:" /etc/subuid /etc/subgid
   ```

4. Start Docker as the user, and on every login after:

   ```bash
   systemctl --user enable --now docker.socket
   ```

5. Point the `docker` command at it:

   ```bash
   docker context create rootless \
     --docker "host=unix://$XDG_RUNTIME_DIR/docker.sock" && \
     docker context use rootless
   ```

The system's own `docker.service` stays off.

Sources:

- [1] https://wiki.archlinux.org/title/Docker
- [2] https://aur.archlinux.org/packages/docker-rootless-extras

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
