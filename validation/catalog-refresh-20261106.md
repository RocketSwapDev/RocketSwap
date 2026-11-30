# Catalog and package-key refresh — November 6, 2026

Applied the owner's fresh `ProductDump.json`, `TitleDump.json` and `KeyDump.txt`
to the `RS-V2.6.1` working copy. The original `storm new pfp` folder and the
supplied dump files were not edited. Dumps are parsed as data only.

## Changes

- **Keys:** 2 new unique AES-256 keys; 1,135 total. All prior valid keys remain.
- **Items:** no new product IDs; 9,480 total. Seven existing rows are refreshed:

| Product ID | Item | Change |
| --- | --- | --- |
| 5098 | Battle Bus engine audio | Quality: Limited to Common |
| 13028 | World Champs goal explosion | Quality: Common to Limited |
| 13036 | Honor Clash | Replaces unresolved localization label |
| 13040 | En Garde | Replaces unresolved localization label |
| 13052 | Jousting Lance | Replaces unresolved localization label |
| 13111 | Honor Duelist | Replaces unresolved localization label |
| 13141 | Octane: LCV Steel | Replaces unresolved localization label |

- **Titles:** 2 new entries; 1,553 selectable catalog entries total:
  `S24_SHOTSONTARGET_TRACKER` (`Shots on Target: {StatValue}`) and
  `S24_SHOTSALMOSTONTARGET_TRACKER` (`Shots Almost on Target: {StatValue}`).
  Templates are retained exactly as supplied; this refresh does not implement
  any new stat-counter behavior. Existing titles are unchanged, and four legacy
  titles absent from the dump are retained. Empty None/XP sentinels are excluded.
- **Paintability:** no flag changes. The owner-confirmed Cosmological (11330)
  exception, existing item icons and all helper unlock methods are preserved.

## Files and validation

The main item/title TSVs, paintability provenance, all four helper/source item
JSON catalogs and all eight helper/source key files are synchronized. The import
tool now accepts `--source-date` so a later refresh does not retain its old
hardcoded November 2 provenance. Reports include added title IDs and changed
title counts.

Source snapshots, SHA-256 receipts, original file backups, the apply report,
independent verification and a second dry-run report are under
`build/catalog-refresh-20261106/`. The second import dry-run reports zero new
keys, items, titles or metadata changes. All 15 output file hashes match the
applied report; product/title uniqueness, key sizes/uniqueness, incoming and
historical key retention, title preservation, icon mappings, paintability flags
and helper catalog fields were verified independently against the snapshots.

The existing local test build at
`release/2.6.1/RocketSwap-2.6.1-local-test/` receives the same runtime data and
updated paintability README. Both its repair archive and the source repair
archive are regenerated and checked against every helper file. The complete
local-build SHA-256 manifest is refreshed after packaging. App/helper binaries
do not need rebuilding: these catalogs and keys are read from runtime files.

No game was launched, installed game file modified, release published, server
deployed, or Git commit/push performed. This data refresh does not change the
menu revision allowlist or solve RS-H05 by itself. The subsequent compatible
menu/inventory patch is documented in
[GAME-UPDATE60-COMPATIBILITY-2026-11-06.md](GAME-UPDATE60-COMPATIBILITY-2026-11-06.md).
