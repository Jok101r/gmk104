# Installers

All three installers (macOS `.dmg`, Windows `.exe`, Linux `.AppImage`)
are built in CI on a git tag of the form `vX.Y.Z` — see
`.gitlab-ci.yml`, stage `release-build`. A local build is described in
`BUILDING.md`; the packaging steps themselves are in the
`.gitlab-ci.yml` comments and in
`installer/windows/zuoya-configurator.iss`.

## Signing and notarization

- **macOS**: the `.app` is **ad-hoc signed** (`codesign --force --deep
  --sign -`, added to `release-build:macos` in `.gitlab-ci.yml` and to
  `build-macos` in `.github/workflows/release.yml`) — free, no Apple
  Developer ID needed, but it is NOT the same as a real Developer ID
  signature and the app is NOT notarized. In practice this means:
  - You'll still see "can't be opened because the developer cannot be
    verified" on first launch — open it via right-click → "Open".
  - You should NOT see the harsher **"... is damaged and can't be
    opened. You should eject the disk image"** message, which is what
    Gatekeeper shows for a completely *unsigned* binary once it's
    quarantined (downloaded via a browser) on current macOS —
    right-click → "Open" does not fix that one. If it still happens
    anyway (e.g. an older release built before this was added, or a
    Gatekeeper policy change on a newer macOS), the fix is the same
    either way: drag the `.app` to `/Applications`, then in Terminal:
    ```bash
    xattr -cr "/Applications/Zuoya Keyboard Configurator.app"
    ```
  - Getting rid of the right-click warning entirely requires a real
    Apple Developer ID certificate ($99/year) plus notarization
    (`codesign` with that identity, `notarytool submit --wait`,
    `stapler staple`) — not done yet, tracked as future work below.
- **Windows**: the `.exe` installer isn't signed with a code-signing
  certificate — SmartScreen will show "Windows protected your PC" on
  first launch ("More info" → "Run anyway"). Unlike macOS, there's no
  free ad-hoc equivalent that helps SmartScreen's reputation system —
  only a paid OV/EV code-signing certificate does.
- **Linux**: an AppImage doesn't require a signature to run (that's
  not how Linux works), but it also isn't verified by anything —
  standard practice for AppImage distribution without publishing to a
  separate package repository.

## Future work: full Apple notarization

Left unnotarized deliberately for now — an Apple Developer ID
($99/year) costs money and requires separate organizational setup
(an actual Apple ID enrolled in the paid Developer Program) unrelated
to the code itself. If/when that's obtained: import the "Developer ID
Application" certificate into CI as a secret, `codesign --sign
"Developer ID Application: ..."` in place of the current ad-hoc
`--sign -`, then `xcrun notarytool submit ... --wait` and `xcrun
stapler staple` on the `.dmg` before uploading it. Replace the actual
signing status described above rather than leaving it out of date.
