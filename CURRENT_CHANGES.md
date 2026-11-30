# Underglow brightness slider — October 21, 2026

Miscellaneous > Underglow now has a saved 0–200% brightness slider. 100% matches
the previous intensity; 0% removes the light. Brightness applies to garage and
match lighting on the next launch, remains saved when toggled off, and is part
of the preparation-cache identity. Legacy settings retain 100% by default.
Native settings, rebuilt frozen-helper package/VM/recovery and cache checks
pass. The local complete 2.5.0 release and matching repair archive are refreshed;
prior fixes remain included. See validation/underglow-brightness.md. In-game and
slider visual acceptance is pending; no game/user state was changed in tests.
The 200% extension preserves the default and adds 150%/200% settings, compiled
lighting, cache and recovery checks. Current release evidence is under
build/underglow-brightness-200/.

# Reported launch/recovery errors — October 21, 2026

Reproduced the reported TAGame restore-verification failure with an inactive
swap journal retaining a previous lower-layer baseline. Repeated cleanup now
preserves already-restored files; active restores still verify their immutable
backup. Unused Alpha Boost color recovery no longer starts its texture helper.
Nested installation folders, selected-launcher preparation, manual fallback and
UTF-8 folder settings are corrected. Supplied restore/pack/missing-file causes
and Windows Application Control failures receive specific public messages.
Incompatible texture mappings and external-file ownership guards remain enforced.
The public local 2.5.0 release and matching repair archive are rebuilt. Focused
source and final packaged-helper tests pass. Windows policy blocks still require
an approved build; affected packs and remote missing paths need their own input.
See validation/launch-errors-rs-e01.md. In-game acceptance is pending.

# Menu appearance RS-H05 fix — October 21, 2026

Confirmed an unsupported newer stock-menu revision in the banner installer,
despite that revision already being accepted by native appearance preparation.
Added the matching banner/preset UI package, exact-original cleanup and portrait
compatibility. RS-H05 now distinguishes unsupported game files, missing/bad app
assets, recovery backups, cleanup startup and file access. Native compilation,
three-revision menu recovery, package/bridge checks, actual portrait preparation
and inventory regressions pass. Current source `assets/` helpers are rebuilt;
the original `portable/` snapshot is preserved. No new release was published.
Live in-game acceptance is pending. See validation/menu-appearance-rs-h05.md.

# Offline inventory launch fix — October 21, 2026

Offline queues now replay automatically when the authenticated HTTP inventory
inbox connects. New queued items stay out of prepared saves and inventory-refresh
injection until the game acknowledges their reward, preserving the first NEW
ITEM reveal. Delivery keeps the original instance IDs, retries missing replies,
and restores saved selections on each new game/session capability. Existing
confirmed items remain cached for preset recovery.

Focused source tests, 131-item HTTP launch/relaunch/ACK/retry/rejection fixtures,
and rebuilt helper inventory/serialization contracts pass. The full Python suite
also includes preset tests requiring `tools/SaveDataBridge/preview-natural.save`,
which is absent from this handoff. Actual in-game offline spawn and popup
acceptance is still pending. The original `portable/` qa.1 snapshot is preserved;
rebuilt current helpers are in `assets/` and a runtime patch is in
`build/offline-spawn-fix/RocketSwap-offline-spawn-fix.zip`.

# Current development snapshot — October 20, 2026

Workspace: **67.0 RocketSwap RUSHED**. Application: **2.5.0-qa.2**.
Rocket League compatibility: Windows build **10897**.

The owner confirmed that the completed features work, including online access,
name spoofing, ping spoofing and live item spawning.

- Native underglow garage controls, icon proportions, mode selection and hover
  color previews; light ownership is restricted to the local player.
- Native local profile pictures with corrected pixels and the scoreboard and
  Play-button freeze fixes.
- Simplified Miscellaneous panels and navigation, including profile pictures,
  camera controls and underglow after Performance.
- Preset persistence and spawned paint-finish restoration across gameplay and
  goal respawns; selected-item batches use their own validation.
- Persistent certificate identity/trust by default, with optional automatic
  certificate removal. Correct account lookup and name-proxy cleanup.
- Official online connection retained after the game update. Local spawning
  uses a separate HTTP reward inbox, with game acknowledgements, stable item
  IDs, batched delivery, retry handling and exact session-file recovery.
- Ping settings are applied through the local controller's existing reporting
  function. The local display keeps real ping. Restart after setting changes.
- Verified cosmetic preparation caching and direct reserved-record checks.
  Repeat isolated preparation of all eight relevant game packages measured
  about 21 seconds; cached PFP and underglow each took under a second live.
- Reduced repeated title/paint-finish launch preparation by probing only the
  relevant encrypted blocks while selecting a package key, then retaining full
  validation. The public 2.5.0 helper produced identical game bytes in isolated
  tests; preparation plus verification fell from about 22 seconds to 2.3 seconds.

Validation includes cache integrity/invalidation, portrait pixels and recovery,
ping function guards, single/bulk/painted inventory delivery, acknowledged
success, rejection/retry/reconnect handling, title regressions, native launch
rollback, and exact eight-package restoration on isolated copies. The final
in-game confirmation came from the owner.

The source and required runtime inputs are included. `portable/RocketSwap.exe`
is the original qa.1 development snapshot. The rebuilt qa.2 release is under
`release/2.5.0/RocketSwap-2.5.0-qa.2/`, with its complete runtime assets.
The public build is separately compiled without the private restriction at
`release/2.5.0/RocketSwap-2.5.0/`. Both builds are prepared locally.
Install Git LFS and run `git lfs pull` before using it. This snapshot does not
publish a public application release.

Local logs, account settings, signing material, capture files, game backups and
temporary build output are excluded. Some package-level investigation tests
require locally generated fixtures from the supported installed game; these
large/local fixtures are not part of the share snapshot.
