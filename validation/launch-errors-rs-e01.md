# Reported RS-E01 causes — October 21, 2026

The owner supplied several distinct diagnostic causes that the public privacy
filter replaced with the same RS-E01 message. The complete local test release
at `release/2.5.0/RocketSwap-2.5.0/RocketSwap.exe` includes the fixes below, along
with the earlier offline inventory and menu compatibility fixes. Nothing was
published or uploaded.

## Reproduced and fixed

`SwapperBridge restore-all` compared TAGame against an old immutable baseline
even when the central journal had no active redirects. That baseline can contain
an underglow/color layer which has already been correctly removed. An isolated
fixture against the previous shipped EXE reproduced the exact supplied error:
`Restore verification failed: TAGame.upk does not match the immutable pre-swap backup.`

Only a central package restored by the current operation is now checked against
that operation's baseline, before other cleanup helpers run. Inactive journals
leave the live package untouched. Active transaction hashes, immutable backup
verification, atomic replacement, auxiliary/body recovery and unknown-change
guards remain enforced.

Cleanup also started the Alpha Boost color helper for every previously used
installation, even without a color session. It now skips that helper when its
recovery record is absent. A pending record, including malformed contents, still
requires recovery and is retained if the helper is unavailable.

Game-folder detection could find an executable in a nested `rocketleague` folder
but return its containing folder to package helpers. Detection now returns the
actual folder containing Binaries and TAGame. Preparation and launch use the
selected launcher's detected installation, with the manually selected folder as
fallback; Heroic uses the manual folder first. A Heroic launcher executable alone
does not count as an installed game. Preparation rejects a missing game folder
before changing packages. Folder settings use UTF-8 and no longer convert the
confirmation message through the Windows ANSI code page.

## Diagnosed; different recovery required

- Windows error 4551 means Application Control blocked the helper, confirmed
  using the local Windows error description. A code change cannot authorize a
  blocked executable. The app reports RS-H07 and directs affected users to an
  administrator-approved build. Missing helpers, access denial, incompatible
  executables and other startup failures receive separate guidance. The safety
  watcher remains mandatory; no security settings were changed.
- The native "changed outside avatar preparation" message is an ownership guard
  shared by native features, including underglow. It can occur while a later
  title layer is still installed, or after an external edit/update. The fixture
  proves that reverse-order cleanup succeeds while premature native cleanup
  preserves the title bytes and recovery record. Unknown edits are still kept;
  they are not forcibly overwritten to make the error disappear.
- The Fennec duplicate-target and Octane missing-curvature messages reject pack
  fields that cannot map one-to-one to the selected material. These checks run
  before texture writes. They now display RS-T01 and ask for the original
  compatible material/pack. No texture aliases were invented and no rendering
  compatibility is claimed without the affected pack.
- The withheld missing-file/process paths do not identify which input is absent.
  Recognized missing-file reports now show RS-F01 with app repair, game-folder
  and custom-texture guidance; unclassified startup failures show RS-H06. The
  full release's helper files were checked, but those remote machines' missing
  paths cannot be established from the supplied redacted log.

Known causes become fixed, actionable public text before the existing privacy
filter. Raw paths/package names stay out of toasts and the public console.
Existing separately consented, redacted diagnostics retain the original cause.
The launch page now preserves the title service's specific startup result.

## Validation

- Native Release application compilation; launch and menu contracts.
- Public error contracts cover every supplied cause, Windows failure codes,
  unknown private output, and repeated sanitization.
- Folder contracts cover direct/nested Epic/Steam paths, UTF-8 roundtrips,
  selected launcher/manual fallback, missing files and incomplete installations.
- `tools/swapper-restore-test.py` runs the actual rebuilt single-file helper on
  isolated small package/journal fixtures: stale inactive baseline, active
  transaction restoration, native ownership guard, exact reverse cleanup,
  repeated cleanup, corrupt active backup, unnecessary missing color helper,
  and mandatory pending color recovery. It passes against the final release.
- Existing swap gate serialization/abandoned-owner checks and nine native
  recovery/pixel checks pass. The broad native suite initially lacked its local
  diagnostic fixture folder and decrypted Startup package; recovery/pixel checks
  were rerun with an isolated fixture root. Texture tests requiring that absent
  local decrypted package were not claimed as passed.
- Final packaged executable/DLL checks and season-reward smoke tests pass.
  The rebuilt repair archive verifies all 4,476 helpers against the release.

Only the release application and single-file swapper helper changed in this
update. Other packaged runtimes, including the earlier inventory/menu fixes,
remain intact. Previous release binaries/archive are retained under
`build/launch-recovery-fix/previous-release/`. Evidence is recorded under
`build/launch-recovery-fix/`; the portable manifests contain the final EXE hash.

Installed game files, user settings/backups, and security policies were not
changed. Affected-user launches and in-game acceptance remain to be tested.
