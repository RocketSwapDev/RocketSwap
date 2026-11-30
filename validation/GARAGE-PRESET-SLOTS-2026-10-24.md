# Garage preset slots — October 24, 2026

Preset codes now save into Rocket League's actual Garage preset list. The
destination picker defaults to creating a new slot. Users can choose a numbered,
named existing slot and explicitly confirm its replacement. Neither operation
changes which preset is selected in game. Export reads the chosen saved slot;
it no longer depends on Customize Car being open. Old auto-equip markers are
retained for optional library migration, but are no longer applied during launch.

The screen uses RocketSwap's existing components: a shared Garage destination
picker, share/import panels and an expandable design library with two team
previews. It does not copy the external Loadout Manager layout. The existing
Instant Suite panel and prior error fixes are retained.

## Formats and workflow

- RocketSwap RS1 and RS2 codes remain compatible.
- Copied BakkesPlugins/BakkesMod version 2, 3 and 4 car codes are decoded locally.
  The Browse cars button opens https://bakkesplugins.com/cars. Paste the actual
  car code from the site, rather than its page URL.
- Bakkes codes can specify only part of a car. Unspecified parts/colors are
  resolved from the selected saved slot, or the currently selected saved car
  when creating a new slot, at preview time. The full resulting design stays in
  the library. Changing the destination afterward does not change that preview.
- Nonzero team-branded wheel overrides, unknown slots/paints, damaged checksums,
  truncated data and unsupported future versions fail explicitly. No plugin or
  BakkesMod runtime is needed.
- Close Rocket League before saving a slot. Then launch through RocketSwap and
  select the imported preset in the game's Garage. Reading/exporting is allowed
  while the game runs, but represents the last saved design.

Protocol references: the primary
[BakkesModLoadoutLib source](https://github.com/bakkesmodorg/BakkesModLoadoutLib),
[rl-loadout-lib](https://github.com/Longi94/rl-loadout-lib), and a copied code from
[BakkesPlugins car 511](https://bakkesplugins.com/cars/511).

## Save integrity and recovery

The save bridge appends a cloned LoadoutSet and two independent team Loadout
objects, updating only the profile's LoadoutSets list before applying the design.
It supports the actual fixed-array Loadouts ObjectProperty layout. Existing
presets, the EquippedLoadoutSet reference, unrelated profile values and item
data are preserved and validated. Replacement targets only the chosen preset;
unusual shared team objects are refused with a create-new-slot instruction.
The 50-slot game limit is enforced.

Save revisions and modification times guard against stale UI choices and
external edits. Writes are staged, full backups are hash-verified, and a flushed
pending journal records the source, applied hashes, palette state and newly
registered local item IDs before committing. If interrupted, the next import,
session preparation or cleanup can roll back exactly its own changes. Recovery
retains evidence and refuses to overwrite externally changed files or corrupt
backups. Retired session watchers cannot recover a newer owner's import.

Custom colors use the existing palette system. The follow-up paint correction
reuses matching accessible colors before adding a custom row, and enforces the
game's byte-sized color IDs. See `PRESET-PAINT-FIX-2026-10-24.md` for the format
correction and capacity rules. Item ownership continues through the existing
local registry and session recovery system.

## Validation

- Release application and standalone native code-contract target built.
- Native contracts passed for real v3 website code, the upstream v4 example,
  v2, both teams, paint/colors, inheritance, RS roundtrip and invalid/unsupported
  input refusal.
- 38 Python save, cleanup, discovery and registry tests passed. They cover
  creating/replacing slots, preserving selection/progress/other cars, Unicode
  names, multiple independent color sets, session cleanup/replay, stale revisions,
  a save changed after initial validation, shared team objects, game-running
  refusal, 50-slot limit, legacy auto-equip retirement and interrupted multi-cache
  recovery including corrupt/external-change and retired-watcher cases.
- The frozen helper passed real CLI list/export/new-slot import with both teams,
  current-car preservation, stale revision refusal and completed journal checks.
  Existing frozen inventory, three-cycle preset persistence and independent
  watcher readiness tests also passed.
- Headless renders use the actual compiled PresetsPage, widgets, fonts and
  catalog art with isolated sample data and stubbed save services. Normal,
  760px stacked, 125% scaled and game-running layouts were visually checked.
  These are UI renders, not screenshots of a live game import.

Evidence and build scripts are in `build/preset-slots/`. The broader legacy
`test_car_preset` suite still requires the absent `preview-natural.save` fixture;
those missing-fixture tests are not represented as passing here.

## Local package

The complete local test folder is
`release/2.5.1/RocketSwap-2.5.1-error-fixes/`. It receives the rebuilt app,
save bridge and matching verified repair archive; package-manifest.json records
the final hashes. Source assets also receive the same save bridge and repair
archive for future builds. Other prior fixes remain included. Pre-change app,
helper and manifest copies are retained in `build/preset-slots/before-package/`.
The final package audit found exactly four expected changed files and 15,478
unchanged files, with no payload additions or losses. Each repair archive was
verified against all 4,470 staged helper files.

The actual user's save was inspected read-only to verify the schema. All save
writes and import tests used disposable fixtures. No installed game files or
real user saves/settings were changed. The user subsequently confirmed slot
creation works in Rocket League. Visual acceptance of the follow-up color
correction is pending; no version was published, uploaded, committed or pushed.
