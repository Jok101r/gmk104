# Installers

All three installers (macOS `.dmg`, Windows `.exe`, Linux `.AppImage`)
are built in CI on a git tag of the form `vX.Y.Z` — see
`.gitlab-ci.yml`, stage `release-build`. A local build is described in
`BUILDING.md`; the packaging steps themselves are in the
`.gitlab-ci.yml` comments and in
`installer/windows/zuoya-configurator.iss`.

## Signing and notarization — NOT configured

None of the three installers is signed:

- **macOS**: the `.app` is not signed with an Apple Developer ID and
  is not notarized — there's no developer certificate. On first
  launch Gatekeeper will show "can't be opened because the developer
  cannot be verified" — open it via right-click → "Open" (or `xattr
  -cr Zuoya\ Keyboard\ Configurator.app`, if installed from a mounted
  `.dmg` rather than through Finder).
- **Windows**: the `.exe` installer isn't signed with a code-signing
  certificate — SmartScreen will show "Windows protected your PC" on
  first launch ("More info" → "Run anyway").
- **Linux**: an AppImage doesn't require a signature to run (that's
  not how Linux works), but it also isn't verified by anything —
  standard practice for AppImage distribution without publishing to a
  separate package repository.

Left this way deliberately — code-signing certificates (especially an
Apple Developer ID, $99/year) cost money and require separate
organizational setup unrelated to the code itself. If/when they're
obtained, add a signing step to the corresponding `release-build:*`
job — replace the actual "unsigned" fact in this file rather than
leaving it out of date.
