# RS-H05 menu appearance investigation — October 21, 2026

The screenshot shows a nonfatal warning from `InstallMenuTicker`, followed by a
successful game-process start. This feature installs the menu banner/preset UI;
the screenshot does not identify the exact internal failure branch. The old
console used one generic "verify game files" message for missing assets, bad
integrity, unsupported revisions, backup failures, watcher startup and writes.

## Confirmed compatibility defect

The installed stock game shell and a separately verified original backup both
have SHA-256 `5a636b32161918571b4a46111b995ad3d50fcd6a41c4c8ace89d97f307c1bdf1`.
The native appearance helper already supports this original in `UPDATED_STOCK`.
The banner installer only knew the older `7586ff85...` and `10f4abf4...` originals.
It therefore classified the newer valid shell as an unsupported revision, skipped
installation, and showed the same RS-H05 warning as the screenshot. Verifying
valid game files does not fix this mismatch. This is a reproduced cause, not
proof that every reporting user encountered this same branch.

## Local correction

- Built a dedicated `GFxShell_SF.updated.upk` from the exact newer stock shell.
  Its SHA-256 is `daa5cd5d3fbb823be0104ab8517347c90c310b0e94f46a3c849e3e351be99356`.
  The builder retains the existing verified compiled preset bridge and changes
  only the three intended UI movie allocations. Full decrypted-package
  roundtrip validation preserves all unrelated bytes and object allocations.
- Centralized native menu revision selection for installation, explicit
  restoration and startup watcher recovery. Unknown revisions stay untouched.
- Added the corresponding exact-original selection to the detached cleanup
  helper, and taught portrait preparation to verify/back up this ticker's own
  newer original instead of requiring the older revision.
- Split the public RS-H05 message by actual failure reason. Unsupported game
  revisions recommend updating RocketSwap; missing/bad application assets
  recommend repairing RocketSwap. Backup and file-access failures are distinct.
- Added a default-on `ROCKETSWAP_STAGE_ASSETS` build option so local compile checks
  can avoid duplicating the full runtime on low-disk-space machines. Production
  builds still stage assets by default.

## Validation

Passed: banner and preset-bridge structure for all three shipped menu revisions;
native revision selection and sanitized actionable console messages; native
launch contracts; recovery against all three real original/patched package
pairs; running-game, concurrent-edit, bad-backup and watcher lifecycle guards;
actual portrait preparation with the old/current and updated tickers, followed
by exact restoration of all four original packages and wrong-revision backup
refusal; four preparation-cache tests; rebuilt appearance runtime startup; and
packaged inventory/title regression contracts after the cleanup-helper rebuild.

The native application compiled successfully. All generated helper runtime files
were hash-verified when copied into current `assets/`. The application was built
with asset staging disabled, so `build/menu-appearance-fix/native/bin/RocketSwap.exe`
is a compile-check output, not a standalone installation. Previous helper bytes
are in `build/menu-appearance-fix/original-helpers/`.

One staging attempt exhausted disk space. With explicit user authorization, only
this task's incomplete `build/menu-appearance-fix/native/bin/assets` copy was
removed. Validation resumed with smaller outputs. Original source assets, the
qa.1 portable snapshot and installed game files were preserved.

No release was published or deployed, and no installed game package was changed.
Actual in-game banner/preset/portrait acceptance still needs testing in a complete
new application build. Other users' exact RS-H05 causes require the underlying
diagnostic reason or the improved per-cause console messages.
