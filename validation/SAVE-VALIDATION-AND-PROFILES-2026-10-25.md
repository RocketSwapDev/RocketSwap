# Save compatibility, automatic detection and recovery — October 25, 2026

## Backup and scope

The full current workspace was backed up **before any project changes** to:

`C:/Users/1/Music/RocketSwap backups/2026-10-25-before-save-validation/`

`RocketSwap-current-state.zip` includes 82,729 regular files, 14,912,127,122
source bytes; archive size 9,090,397,726 bytes. Every archive entry was reread
and verified against its source SHA-256; source metadata was rechecked before
editing. `backup-manifest.json`, `SHA256.txt` and `RESTORE.txt` are beside it.

Archive SHA-256:
`9fa0f2a66aa48fb9ecb9b57005783baee7c15ea70a5f13ab60321bb3b5018330`

Implemented the supplied `HANDOFF-SAVE-VALIDATION-AND-PROFILE-SELECTION.md`.
No original/private incident fixtures were supplied on this PC. No live game was
launched, no real save was written, and no public upload, commit or server change
was made. Existing title/certificate, Instant Suite, real Garage slots, paint
encoding, clean Presets UI and empty-decal/replay changes remain included.

## Cause and resulting behavior

The old parser assumed its decrypted header layout before reading a variable
length at byte 20. The incident's intact unsupported header therefore produced
an impossible offset. Newest-file discovery could select an unrelated account
with a future timestamp, while cleanup parsed every discovered save regardless
of ownership. Reinstalling the same parser did not resolve either issue.

One shared read-only validator now checks the envelope, exact payload length,
AES alignment, Rocket League CRC, recognized layout, versions, all table/data
spans, strings, counts, recursion/work limits, property streams, object references
and required inventory/loadout/notification structures. Both vendor parsing and
mutation builders use it; CRC checks cannot be bypassed by `check_crc=False`.
There is no guessed legacy conversion or engine-868/account/filename-size rule.
An intact unsupported layout is reported separately from damaged/truncated data.

Reads use bounded, stable snapshots. Identity compares Windows file identity,
size and write time; content hashing prevents same-size/same-time stale cache
reuse. Windows `fstat`/`Path.stat` creation-time semantics differed on overwrite,
so creation time is deliberately excluded. Cached parses are copied for callers.
Every production save commit rechecks source identity/content, game closure,
staged output and a verified backup; save ordering timestamps are preserved.

## Automatic detection policy — no save picker

Launch retains the normal launcher cards and Launch game button. There is no
save picker, no reading/saving of user profile choices, and no requirement to
select a save before launching. This follows the owner's explicit direction.

- Native inventory/title reads, removals, presets, preparation and watchers
  receive the selected launcher. Heroic uses the Epic save tree.
- The helper uses explicitly supplied trusted game-account context when present.
  On Steam it also reads the local ActiveProcess account/PID, verifies that PID
  currently resolves to `steam.exe`, then uses the individual public SteamID
  layout to match the profile family. A stale/missing PID or another process name
  is not accepted. No login tokens, passwords or credential cache is read.
  SteamID representation follows [Valve's public CSteamID definition](https://github.com/ValveSoftware/GameNetworkingSockets/blob/master/include/steam/steamclientpublic.h).
- The desktop does not have a closed-game authenticated Epic SDK identity.
  Linked/spoofed Epic IDs are never substituted for
  game ownership. Without current account context, detection uses compatible
  save activity within the chosen launcher. This is a local heuristic, not proof
  of authenticated ownership; real shared-PC account switching still needs live
  acceptance, particularly Epic/Heroic and incorrect system clocks.
- All candidates are validated before automatic ranking. Unrelated unsupported
  families are skipped with diagnostics, so future-dated legacy saves cannot
  outrank a supported profile. When a known active/explicit account is unsupported
  or missing, the helper fails specifically without falling back to another user.
- Documents discovery covers redirected Windows Documents, normal Documents,
  OneDrive variants and Unicode paths. Physical/path aliases are deduplicated.
  Platform, canonical parent and filename stem group base/numbered rotations;
  filenames are grouping hints, not authentication.
- Within the eligible compatible families, normal timestamps rank above times
  more than 24 hours ahead. If all compatible candidates are future-dated, a
  compatible target remains eligible. Preparation changes only its own matching
  compatible rotation family and retains save ordering timestamps.
- Any old experimental `save-profile-selection.json` is ignored and preserved;
  it cannot force a different target or block the automatic flow. Nothing creates
  this file. `--list-save-profiles` is diagnostic output only; `--profile`,
  `--account-id` and `--save` remain explicit developer diagnostics/context.
  An invalid explicit target never triggers fallback or restores another file's
  interrupted preset transaction.
- `--documents-root` isolates discovery for diagnostics/tests. Isolated roots do
  not inherit the real Steam client's login; normal Windows discovery does.

## Per-file recovery and legacy migration

`save-recovery-targets.json` records canonical source, platform/profile key,
owned stable instance IDs with product/paint/title attributes, before/applied
hashes, verified backup path/hash, operation, nonce and pending/applied/cleaned
state. The record and local inventory ownership are durable **before** atomic
save replacement. Interrupted preset imports retain their existing multi-file
journal and verified backups; recovery also validates those targets and refuses
external changes or a newer session owner.

Cleanup first validates required targets. Unsupported, invalid, locked, changing
or ownership-conflicting required targets return recovery pending and retain
backups, ledgers and journals. Invalid per-file ownership is never silently
discarded. A failed commit also keeps pending evidence. Cleaned per-file IDs stay
recorded so removed selections reintroduced by an older cloud/cache generation
can still be cleaned. No save is deleted, relocated or reset to make discovery
succeed. Direct diagnostic CLI writes/removals now share these guarantees.

Pre-fix global ownership lacks reliable modification history. Migration keeps
the global ledger intact and scans supported candidates read-only. Only an
actually referenced matching instance ID **and** matching product/paint/title
establish ownership for an untracked file. Canonical per-file preset replay plus
matching global ownership establishes a required legacy target. Unsupported or
unavailable untracked files are preserved and recorded as skipped diagnostics,
not guessed to be modified. Thus the program cannot prove cleanup of an unknown
unsupported legacy file: its evidence remains for support/manual investigation;
successful scoped recovery does not claim that all files in Documents were
restored. No blanket exception-and-continue applies to required targets.

Pending rewards are excluded from pre-insertion until ACK, including the preset
import path. Skipping a save does not ACK a reward. Watchdog recovery preserves
its owner token and writes one deduplicated private pending diagnostic instead
of silently retrying forever without evidence; retry delay backs off to 30s.

## Errors and privacy

Fixed, non-colliding public mappings are shared by the helper and desktop:

| Code | Meaning |
|---|---|
| RS-S01 | Selected unsupported format |
| RS-S02 | Selected data could not be verified |
| RS-S03 | Automatic save identity unavailable |
| RS-S04 | Temporarily unavailable/changing save |
| RS-S05 | Managed save recovery remains pending |

Private structured causes retain operation/stage, filename, layout/bounds,
selection decisions and skipped reasons. A required-target failure also retains
its original nested diagnostic. Native callers preserve these separately from
fixed public messages; Presets inline errors are sanitized too. The primary
Launch failure is recorded before rollback; secondary failures use Session
cleanup and do not replace or duplicate the primary report. Existing diagnostic
consent/redaction/report deduplication is retained. Paths and inventories are
not placed in public toasts, console messages or validation screenshots.

## Changes and validation

Core source: `save_profiles.py`, `save_recovery_targets.py`, `save_mutation.py`,
vendor `_validation.py` (new); vendor `_binary_parser.py`/`_file_io.py`,
`spawn_item.py`, `session_recovery.py`, `car_preset.py`, `game_preset_slots.py`.
Native: new `SaveProfiles.h/.cpp`; `LaunchSupport.cpp`, `PlaceholderBackend.cpp`,
`CarPreset.cpp`, `InventoryErrors.h`, `SessionFailure.h`, `LaunchPreparation.h`,
`LaunchPage.h/.cpp`, `PublicError.h`, and Presets inline error handling.
Tests update valid synthetic headers and old timestamp-only discovery assumptions;
new synthetic validation/profile/recovery/mutation/default-frozen regressions
and native launch/public/session contracts exercise the changed behavior.

Evidence is under `build/save-profile-fix/`:

- `all-source.log`: 75 targeted source tests pass, retaining the prior targeted
  save/discovery coverage and adding validation/recovery/automatic detection
  cases, including live Steam-process identity checks and ignored old picker state.
- Six freshly frozen helper checks: default profile discovery, inventory,
  preset persistence, Garage slots, independent watcher and exact native-decoded
  Bakkes car 570. Logs are `frozen-*.log`. Default discovery explicitly includes
  mixed unsupported future files, automatic detection without a choice,
  Steam/Epic switching, Unicode roots, rotating caches, explicit no-fallback,
  required recovery pending and untouched pending rewards.
- `native-contracts.log`: native launch ordering/guard, public privacy/error
  mapping, session/config-lock diagnostics and Bakkes codec contracts pass.
- `preview.log` and `launch-*.png`: actual compiled LaunchPage rendered with
  disposable stub services at normal, narrow and 125% scale and while running.
  The normal Launch button is shown with no save-selection panel or popup, and
  launch remains disabled while the game is running. Narrow hero
  layout stacks controls to avoid overflowing the card. The preview never
  starts the real app/game or performs real recovery.
- `local-readonly-probe.log`: four locally discovered supported saves parse
  read-only (355/355/1665/1665 objects). Only counts/outcomes were recorded. This
  caught and fixed terminal strings in variable string arrays; a synthetic
  regression covers it. No private save contents were copied into test assets.
- `source-changes.json`/`.patch`: source hashes and exact diff from the verified
  pre-edit ZIP. `package-verification.json` records final payload hash audit.

Reproduce source tests from `tools/SaveDataBridge`:

```powershell
python -m unittest test_save_validation test_save_profiles test_save_discovery test_save_recovery_scope test_save_mutations test_game_preset_slots test_session_recovery test_cleanup_failures test_local_registry -v
```

`test_car_preset.py` still requires the absent `preview-natural.save`; it was
not falsely reported as passed or replaced with a private user's save. The
synthetic Garage and frozen persistence/car-570 tests cover the exercised preset
paths. The four original incident saves and affected users' real shared-PC
launch/recovery behavior still need live acceptance. No live network/reward
delivery or two-PC Steam/Epic login was claimed from synthetic tests.

## Build, complete portable and repair

The fresh helper was built with Python 3.13/PyInstaller using
`tools/SaveDataBridge/pyi-spec/RocketSwap.SaveDataBridge.spec`, not the other spec.
Fresh build/work output is `build/save-profile-fix/save` and `save-work`.
The native hardened Release build is under
`build/errors-2026-10-24/native`; version remains 2.5.1 with empty
private-build ID. No QA channel/version was invented.

The current complete local portable remains:

`release/2.5.1/RocketSwap-2.5.1-error-fixes/RocketSwap.exe`

The tested native EXE and frozen helper are staged into that existing complete
payload. The source-assets helper is the same binary. Both source and portable
`assets/repair/helpers.zip` were rebuilt with `tools/build-release-repair.ps1`
and verified against their staged runtimes, so Settings Repair cannot reinstall
the old save parser. The unrelated feature runtimes were deliberately preserved
instead of regenerating/protecting them from an older build. Full payload hash
comparison checks no files were added/lost and only the app, save helper, repair
archive and package manifest changed. Other 15,478 payload files stay unchanged.
Version/channel metadata and previously reviewed helper hashes are retained.

Final verified SHA-256 values:

| Output | SHA-256 |
|---|---|
| RocketSwap.exe | `3a9dcfef00a25bc7720700bc9b64af9f14f2c9c054400a7f4f99cbe5136a1dd8` |
| assets/tools/save-data/RocketSwap.SaveDataBridge.exe | `8fd4176b01977099c61a7e70eda2f8c1f99c0d8b9859a1f5555a39e29c61fb08` |
| assets/repair/helpers.zip | `a5c05f14ffbd7fe04d071a4dd070ccc6249f8bed3f0fbff3997ad37335c8844b` |

Source repair archive: `d54a77091c94121f2d2b40cd160f63d2596ab638763a15019d6550d80ef991a3`.
Both repair archives verify all 4,470 entries against their staged runtime.
Their save-helper entries have the same SHA-256 as the tested helper; the
portable repair entry is extracted and the automatic default-discovery regression
is rerun from that extracted executable (`frozen-repaired-profiles.log`).


## Rollback and affected-user check

Use the complete folder above, not a lone copied EXE. On Launch select the game
launcher and launch normally; no save selection is needed.
Keep unsupported saves where they are. If a managed target returns RS-S05, close
the game, let cloud sync finish and retry recovery; keep its backups and ledgers
for support if it persists. Do not delete Documents saves or clear AppData.

For application rollback, close Rocket League and RocketSwap and preserve any
new save/recovery backups and state first. Extract the verified pre-fix ZIP into
a **separate** folder using the included `RESTORE.txt`; its original complete
portable is included. Do not overlay an old parser on a newer install or erase
pending recovery evidence. The workspace backup is not a backup of a user's
Documents/AppData saves. Per-save backups stay beside their saves under
`RocketSwap Backups`; do not restore those blindly after new game progress.

Affected-user acceptance still needed: sign in to the intended Steam/Epic account
on a shared PC, prepare/launch/exit twice with old unsupported saves left in
place, confirm real inventory/progress/presets remain, then switch accounts and
repeat with automatic detection. Check original Launch evidence separately if secondary
cleanup is pending. No public distribution has been performed.
