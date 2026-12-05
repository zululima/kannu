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

Not set up yet: no development team is chosen for Kannu, and every build so far is unsigned
(`CODE_SIGNING_ALLOWED=NO`). An unsigned build is a compile check, not an app to use:

- An iPhone runs only a signed build.
- On the Mac, MarmotKit keeps each account's key in the login keychain. Whether an unsigned build
  reads a key back after a rebuild without a password dialog has not been checked: the app has
  never been run.

`apple/.team-id` and `apple/.device-id` are git-ignored for the team identifier and the iPhone's
identifier, as in Mismeet. The signed build and install commands join CLAUDE.md when the first
signed build has been made with them.
