# RocketSwap v2.6.3 handoff

Work in this `RS-V2.6.3` folder. It is a byte-verified local copy of the v2.6.2 snapshot at Git commit `ee17b8c0`. The source still reports v2.6.2. The fixes below have been investigated and are pending implementation. Keep changes within this copy and leave publishing out of scope.

## Steam launch

- **Confirmed.** Inventory preparation imports `inventory_package.py`, which imports `underglow_package.py`, which imports `probe_underglow_tab.py`. That probe resolves `SOURCE` at import time using Epic manifests or a default Epic path. In `tools/native-cosmetics/native_inventory.py`, this import runs before the selected game root is set. Simulating a PC with no Epic installation reproduced `Expected one installed Rocket League package location` before the inventory compatibility check ran.
- Move the development probe's game discovery out of import time. Use the selected game folder for preparation and the journal's recorded folder for recovery. Cover both paths with Steam-only fixtures, then verify the packaged native helper.

## SaveDataBridge and recovery

- **RS-S05.** Report 13 identified the older installed SaveDataBridge by fingerprint `8fd4176b0197`. The verified v2.6.2 release bundled `2387ed4bcaec`, and GitHub's release ZIP digest matched the locally verified archive. The old binary reproduced the missing managed save failure. The current helper handled the same missing folder and kept its recovery record. How the affected install acquired the old helper remains unknown. Inspect update and Repair for mixed helper versions and check the installed fingerprint against the expected release fingerprint.
- **RS-R02 and TAGame.upk.** Report 16's error was reproduced on a verified stock `TAGame.upk` copy with a stale underglow journal. The user report lacked its actual package hash. In `tools/native-cosmetics/native_avatar.py`, let recovery retire a stale underglow record only when the relevant files are verified stock or otherwise safely resolved. Preserve unknown bytes, backups, and unresolved records. Check mixed-file sessions and repeat recovery.
- **RS-R02 and ProjectX.upk.** Report 14 lacked the package hash and native helper fingerprint. The current helper already clears an inventory-only stale journal when it recognizes the replacement as verified stock. Tests confirmed that it preserves unknown bytes and the journal. Keep that behavior and make recovery reports identify the stage, package hash, and installed helper fingerprint.

## Inventory and menu reports

- **RS-I02.** In `src/backend/PlaceholderBackend.cpp`, `ArmPrivateMatchLoadout` saves the settings and then discards the shared title runtime's load, start, or reload error. Capture the failure and its details at the call site. For the game-open path, the call occurs before live delivery. For the game-closed path, an item may already be registered for later delivery. Make the user message reflect the actual stage.
- **RS-H05 and RS-E01.** Reports 17 and 18 came from the same launch attempt, and report 19 is identical to 18. Menu appearance and then profile-picture preparation rejected `GFxShell_SF.upk`. The observed SHA-256 was `46a29e4415bf1dacb3eeb3a7e4de21bfd312dba01dc4bc6bd762acdb240888bc`. It differs from the verified Epic stock copy and the supported revisions. Return a specific compatibility error for the profile-picture path and capture the package hash and helper fingerprint.
- **Update RocketSwap for this game build before spawning items.** This comes from the `ProjectX.upk` stock check in `tools/native-cosmetics/inventory_package.py`. It is separate from the Steam folder lookup failure. If it persists with the expected helper, obtain and test a verified stock Steam copy before adding any new supported hash. Apply the same verified-stock requirement to the reported menu hash.

## Verification

Use disposable fixtures and copied packages. The investigation passed 25 save recovery and validation tests and ran the installed-version helper comparisons on isolated fixtures. Add focused regression coverage for the Steam-only import, verified-stock and unknown recovery, and captured RS-I02 details. Verify the rebuilt helper and Repair payload together before claiming release readiness. Live tests on the affected PCs are still pending.
