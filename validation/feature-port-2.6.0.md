# Selective feature port — 2.6.0

Source: C:\Users\1\Pictures\v.2.6.0  Rocketswap
Destination: C:\Users\1\Music\v.2.6.0  Rocketswap

Imported custom cars, headlights, wheel trim, cosmetic credit display, neutral UI colors and Arial/Segoe display fonts. Added the required helper modes and reverse-order launch/recovery layering.

Preserved the destination's controller handling, Epic launch detection, update handling, rank/title recovery, existing settings pages and unrelated layouts. Credits match the source behavior: local display, saved for the next RocketSwap launch, not spendable currency.

Validation:
- Native x64 Release build succeeded; version 2.6.0, no private build ID.
- 54 focused Python checks completed: 52 passed; two custom-model pack fixture tests skipped.
- Live credit/item-delivery contract suite passed.
- Packaged helper applied combined wheel trim, headlights and credits to disposable game copies and restored the original bytes exactly.
- Overlay and launch contracts passed.
- Runtime binary validation and packaged reward-level smoke tests passed.
- Repair archive verified: all 4,460 runtime files match.
- Portable folder audit found no PDBs, maps or native/managed build sources.

Release: release/2.6.0/RocketSwap-2.6.0/RocketSwap.exe
Previous release preserved under build/feature-port-previous-release.
Replaced source files backed up under build/feature-port-source-backup.

No public release or update was published. Actual in-game visual acceptance of custom models, headlights, wheel trim and rainbow animation remains to be performed before publishing.
