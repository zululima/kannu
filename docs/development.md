# Development

What a person does by hand once. The commands that generate the project, build and test are in
[CLAUDE.md](../CLAUDE.md) and need none of this.

## Tools

- A Mac with Apple silicon. MarmotKit publishes its Mac binary for Apple silicon only.
- Xcode 27. The app is built with Xcode 27.2; its deployment targets are iOS 18.0 and macOS 15.0.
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
printf '<team id>\n' > apple/.team-id && printf '<device id>\n' > apple/.device-id
```

`xcrun devicectl list devices` prints the iPhone's identifier.

- The Mac app signs with the Apple Development certificate in the login keychain. The signed build
  and install commands are in [CLAUDE.md](../CLAUDE.md).
- The iPhone app is not signed yet. Its build stopped at "No Account for Team": Xcode has no Apple
  Account signed in, and no provisioning profile exists for `app.kannu.ios`. Either an account
  added in Xcode's settings or an App Store Connect API key passed to `xcodebuild` gets one.
- On the Mac, MarmotKit keeps each account's key in the login keychain. Not checked: whether a
  signed build reads a key back after a rebuild without a password dialog. No account has been
  made in the app yet.
