# November 6 — Rocket League Update60.1 compatibility

New local test build:
`release/2.6.1/RocketSwap-2.6.1-update60-test/RocketSwap.exe`.
It includes the earlier save/proxy fixes and fresh catalogs/keys, plus compatible
inventory/menu preparation and recovery for the Epic-verified Update60.1 packages.
Profile pictures, shared titles, Instant Suite, ping and underglow/camber package
checks are included in the compatibility validation. Close other RocketSwap copies
before testing. Installed game files remain unchanged; live gameplay acceptance
is pending. See
[validation/GAME-UPDATE60-COMPATIBILITY-2026-11-06.md](validation/GAME-UPDATE60-COMPATIBILITY-2026-11-06.md).
The earlier local test folder remains a preserved baseline.

# November 6 — fresh CodeRed catalog and key refresh

Imported the new dumps into `RS-V2.6.1`: 2 new keys, 2 new title entries and
metadata updates for 7 existing products; no new item IDs or paintability changes.
The totals are 1,135 keys, 1,553 titles and 9,480 items. Helper copies and the
local 2.6.1 test folder are synchronized, including repair archives. See
[validation/catalog-refresh-20261106.md](validation/catalog-refresh-20261106.md).
The subsequent Update60.1 compatibility work is documented above.

# November 6 — RS-V2.6.1 diagnostic fixes

This workspace is the full SHA-256-verified copy requested by the owner.
`storm new pfp` remains the original. Work here fixes engine string decoding
(RS-S02), missing historical recovery targets (RS-S05), and title-proxy socket
shutdown/startup diagnostics (RS-H01).

See [validation/DIAGNOSTIC-FIXES-2026-11-06.md](validation/DIAGNOSTIC-FIXES-2026-11-06.md)
for evidence, tests and remaining live-acceptance limits. The local test build is
`release/2.6.1/RocketSwap-2.6.1-local-test/RocketSwap.exe`.
No release has been published. Older handoff entries below describe copied baselines.

# November 3 — public 2.6.0 package prepared

The current public package is `release/2.6.0/RocketSwap-2.6.0.zip`.
For the updater-compatible upload filename, use the identical verified
`release/2.6.0/RocketSwap-2.6.0-no-rainbow-car-20261103/rocketswap.zip`.
Both local public manifests now point to the rebuilt folder. See
`release/2.6.0/prepared-builds-20261103.json` and `SHA256SUMS-20261103.txt`.
No publication, Git commit or push was performed.
A final gameplay smoke check of this exact rebuilt package is recommended.

# October 25 — automatic save detection and scoped recovery

The user-requested full pre-fix backup is saved and independently hash-verified:
`C:/Users/1/Music/RocketSwap backups/2026-10-25-before-save-validation/`.
It contains the complete workspace, releases, manifest, ZIP checksum and restore
instructions. It was completed before project edits.

Save reads now share bounded envelope/layout/property validation. Launch keeps its normal flow with no save picker. Saves are detected automatically
using launcher/account context and compatible save activity. Cleanup uses durable per-file ownership, preserves
required recovery failures and safely migrates supported legacy evidence.

See `validation/SAVE-VALIDATION-AND-PROFILES-2026-10-25.md` for selection and
migration policy, changed files, tests, package hashes, limitations and rollback.
The complete local folder remains
`release/2.5.1/RocketSwap-2.5.1-error-fixes/`. No release was published and
no server deployment was made. Affected-user live acceptance is still pending.

# October 25 — empty decal/accessory imports and stale replay

Community car codes now clear omitted optional item slots instead of carrying
over the donor car's decal/accessories. Explicit replacement also invalidates
only its own remembered replay choices, transactionally, so old local decals
cannot return on the next launch. See `validation/PRESET-EMPTY-SLOTS-2026-10-25.md`
for the exact car 570 reproduction, 45 passing save tests, native-to-packaged
import/persistence validation and retry instructions. The same complete local
test folder contains the rebuilt app/helper and verified repair archive.

# October 24 — clean Preset codes layout

Preset codes now use the same compact toolbar, search and saved rows as the
other Presets tabs. Import/export, team preview and game-slot saving use focused
dialogs. See `validation/PRESET-CODES-CLEAN-LAYOUT-2026-10-24.md` for screenshots,
mouse-driven flow validation and package details. The rebuilt native app is in
the same complete local test folder; the corrected paint helper remains included.

# October 24 — imported preset primary/accent paint correction

The user confirmed real slots work, then reported incorrect colors. The save
bridge now preserves UE3 byte color/team fields and the correct TeamPaint
struct size, reuses accessible palette colors and checks saved ID limits.
See `validation/PRESET-PAINT-FIX-2026-10-24.md` for the reproduced cause, 42 passing
tests, frozen helper checks and how to resave an affected existing slot. The
same complete local test folder contains the refreshed helper and repair
archive. Live visual retest of this color correction is pending.

# October 24 — real Garage preset slots and community car codes

Preset imports now create or explicitly replace actual numbered Rocket League
Garage slots. The selected car stays selected, and legacy auto-equip on launch
is retired. Copied BakkesPlugins v2/v3/v4 codes join RS1/RS2 support with full
design previews. See `validation/GARAGE-PRESET-SLOTS-2026-10-24.md` for the workflow,
save transaction/recovery rules, format limits and validation. The refreshed
complete local test folder remains
`release/2.5.1/RocketSwap-2.5.1-error-fixes/`. Slot creation was confirmed
working in game; the paint follow-up above tracks the remaining color retest.

# October 24 — reported 2.5.1 errors

See `validation/REPORTED-ERRORS-2026-10-24.md` for the log-discovery,
title startup/reporting, connection resets, settings-file locks and session-recovery fixes, exact validation and remaining
remote TLS/missing-file uncertainty. The complete local test folder is
`release/2.5.1/RocketSwap-2.5.1-error-fixes/`; the prior portable folder is
unchanged. No upload or deployment was performed for these changes.

# October 21 — v2.5.1 rocketswap project snapshot

The local project folder and GitHub snapshot folder are named
`v2.5.1 rocketswap`. This is a project snapshot label; the current compiled test
application still reports version 2.5.0. The snapshot contains current source,
required runtime assets and validation notes. Local generated builds, release
folders, the older portable snapshot, user state and private credentials are
excluded by the developer-handoff workflow. Build the application from source;
the complete locally tested EXE remains in the local release folder.

# October 21 — underglow brightness and refreshed test release

Miscellaneous > Underglow includes a saved 0–200% brightness slider, applied on
the next launch to garage and match lighting. The complete local 2.5.0 release
contains the rebuilt native appearance helper and matching repair archive,
along with all prior inventory/menu/recovery fixes. Package/settings/cache and
recovery validation is recorded in validation/underglow-brightness.md. Live
visual acceptance is pending. Nothing was published or installed into the game.

# October 21 — reported RS-E01 causes and refreshed test release

The complete public 2.5.0 release also includes the reproduced stale-baseline
cleanup fix, skipped unused color helper, corrected game-folder selection and
specific recovery/startup/pack error messages. See
validation/launch-errors-rs-e01.md for evidence and the remaining policy/pack
limitations. The earlier offline inventory and menu compatibility fixes remain
included. Use `release/2.5.0/RocketSwap-2.5.0/RocketSwap.exe` with its full folder.
No publication or installed-game/security changes were performed.

# October 21 — complete local test release

Launch `release/2.5.0/RocketSwap-2.5.0/RocketSwap.exe` to test both the offline
inventory reward fix and menu appearance compatibility fix. The full independent
release folder includes protected helpers and a verified matching repair archive.
See validation/local-release-2.5.0.md. No upload/publication was performed;
actual in-game acceptance is pending.

# October 21 — menu appearance compatibility

See validation/menu-appearance-rs-h05.md for the reproduced newer-menu mismatch,
matching banner/preset package, exact-original recovery and clearer RS-H05
messages. Native compilation and isolated compatibility/recovery tests pass.
Current source helpers are rebuilt; no release was published. In-game acceptance
is pending. The qa.1 portable snapshot remains unchanged.

# October 21 — offline inventory launch fix

See CURRENT_CHANGES.md and validation/offline-inventory-launch.md. Queued items
now use automatic acknowledged HTTP reward delivery at launch, with pending
items excluded from save pre-insertion so the NEW ITEM reveal remains available.
Source and rebuilt-helper tests pass; actual in-game acceptance is pending.
Current `assets/` helpers are rebuilt. `portable/` remains the original qa.1
snapshot. The two-helper runtime patch is under build/offline-spawn-fix/.

# October 20 — current tested snapshot

See CURRENT_CHANGES.md for the completed compatibility fixes and validation. The owner confirmed online access, name spoofing, ping spoofing and live spawning work. The application version is 2.5.0-qa.2; the original portable/ snapshot remains qa.1. Earlier dated sections below are historical.

# RocketSwap 5.0 - developer handoff

## October 14 follow-up

Shared Workshop, preset, title and session-recovery components are retained.
Historical cleanup records are reference only.
The application version remains 2.4.1; the external v2.5.0 changelog is Unreleased.

Prepared October 12, 2026 from the current RocketSwap 5.0 workspace.
**RocketSwap 5.0 is the folder name. The application version is 2.4.1.**
Start development in this folder; older folders in the share repository are
historical snapshots. See DEV_HANDOFF.md for detailed chronological notes.

## Current build and final test

The single ready-to-run application is `release/2.4.1/RocketSwap-2.4.1/RocketSwap.exe`.
Keep its adjacent assets, update bootstrap and updater together. The application
version remains 2.4.1; the workspace folder name is RocketSwap 5.0.

Recent changes: Preset codes exports/imports complete both-team designs using
shorter RS2 codes (legacy RS1 remains readable). Designs persist in the user's
local preset library until deletion; cards support collapse/expand and a larger
colored Copy code button. Live export/equip requires launching through RocketSwap
and keeping Customize Car open. Genuine owned Black Fennec lookup and duplicate
prevention previously passed in-game tests. Exact colors must exist in the game
palette. Native bridge source and required compiler inputs are retained under
`tools/live-preset-ui`.

JoyToKey is now a Settings button with detection status. Closing RocketSwap while
Rocket League runs shows a Windows error dialog. Magic Rank uses the pinned
IngameRank PNGs, with license and attribution.

The latest export crash was traced to recursive OLE clipboard restoration. The
replacement owns copied format bytes and passed 1000 worker restoration cycles.
The native build and packaged runtime checks passed. **Full in-game export after
this fix is pending the owner's final test.** Do not claim that test has passed.
Custom shader-based SkinID 0 decals (including BDS/Cloud9) remain unresolved;
see the release notes and investigation records before changing material logic.

The latest preset import update uses the native unlocked-item list ahead of the
garage's filtered list, normalizes ownership identifiers, rechecks export caches,
and requires a verified missing-item result before spawning. Regression coverage
includes filtered painted items, shared team variants, partial lookup failures,
code corruption, library persistence and clipboard recovery. The exact reported
preset still requires a live test with the updated build in Customize Car.

## October 12 workspace cleanup

Generated build directories, temporary files, bin/obj and dependency caches are
absent. The historical build-source ZIP now contains only archived source scripts
and source snapshots; old save copies, runtime state and generated build metadata
were removed. It is historical reference, not another application build.
`cleanup-backups` retains compact validation/recovery summaries and archived source.
Source assets and the portable application's assets are intentionally both kept:
the former supports rebuilding, the latter supports the owner's final test.
Required helper runtimes and repair archives are retained.

## Current changes

- v2.4.0 adds donation reminders every 7–14 days with a clear 10-second
  countdown before Close unlocks.

- Combined title catalogue with Swap and Spawn actions; Donate page, launch platform icons and simpler presets export.
- Custom quick chats with keyboard/controller shortcuts and team/global chat;
  custom sounds with upload, trim, preview and removal controls.
- MMR/session tracker and platform overlays, reversible overlay repair, and
  redesigned extended camera settings.
- Lobby selection restricted to ten supported arenas. Menu font/color options
  were removed after a game crash; original-file recovery remains for upgrades.
- Custom decals read actual texture formats and mip metadata, preserve inline
  mip layouts, validate artwork, and recover previous material redirects.
- Spawned items use a durable local registry with backup, stable IDs and launch
  replay. RocketSwap must connect during launch to restore this local inventory.
- Settings > Fix items and titles > Fix connection repairs the matching helper
  files and retries the local connection without deleting saved selections.
- The Discord menu ticker is scoped to RocketSwap sessions. A detached watcher
  restores the verified original menu after game exit, including app crashes,
  and coordinates with season-reward rollback.

## Build

From the repository root, install Git LFS and run `git lfs pull` before opening
this folder. Included helper executables must be real binaries, not LFS pointers.

Requirements: Windows x64, Visual Studio 2022 or newer with Desktop development
with C++, CMake/Ninja, .NET 10 SDK, and Python with the helper dependencies and
PyInstaller.
Pinned .NET tools are in .config/dotnet-tools.json. Runtime inputs are included
under assets/tools; the updater is under tools/update-bootstrap.

Open Visual Studio Developer PowerShell in this folder:

```powershell
cmake --preset release
cmake --build --preset release
```

Output: build/release/bin/RocketSwap.exe with adjacent assets. This native build
uses the bundled helpers. To rebuild changed helpers, run
`./tools/build-feature-runtime.ps1`; see the other tools/build-*.ps1 scripts
for additional helper projects.

For a production portable package, including helper rebuild, protection,
runtime checks and a matching repair archive:

```powershell
./tools/build-production.ps1 -Version 2.4.1
```

Read RELEASE.md and BUILD_INSTALLER.md before publishing. Update the CMake
application version and release metadata deliberately for a new release.
Ship both launchers, the update bootstrap, updater.exe and assets together.
Legacy installer source is retained for reference.

## Verification and release checks

The latest production package passed native/runtime validation, season-reward
smoke tests and repair-archive verification. The final protected title helper
is included here, incorporating the menu watcher/rank rollback coordination.
Decal mip/roundtrip and restore fixtures, inventory registry concurrency/replay
checks, title-repair error contracts and protected menu watcher fixtures passed
during development. Detailed evidence and prior limitations are in DEV_HANDOFF.md.

This handoff is copied and SHA-256 verified; it is not a new published release.
Before publishing, test a fresh build in Rocket League: decal appearance,
spawned inventory after restart, affected-user connection recovery, crossbar
and goal sounds, tracker results and lobby behavior. Camera UI and the latest
menu ticker behavior still need live visual acceptance. Do not reintroduce the
removed menu font/color patch. Tests that access local game backups or proxy
settings require the documented environment; do not run them indiscriminately.

## Clean contents and integrity

Included: editable source, tests, build scripts, required runtime assets,
catalogues, dependencies and release instructions.
Excluded: generated build/release copies, bin/obj caches, debug symbols,
root build logs, local environment files and signing material. User AppData and game installation folders are not part of this copy.
Game recovery backups remain outside the project.

Do not delete assets/tools/**/BackendCompiled or frozen runtime dependencies:
they are required inputs, even when their names resemble build output.
HANDOFF_MANIFEST.sha256 lists every copied file except the manifest itself.
The handoff script checks source and destination hashes during copying:

```powershell
./tools/build-developer-handoff.ps1 -Output 'C:\handoffs\RocketSwap-next' -AsDirectory
./tools/build-developer-handoff.ps1 -Output 'C:\handoffs\RocketSwap-next.zip'
```

After editing files, regenerate the handoff before relying on its manifest.
