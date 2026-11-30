# Garage preset paint correction — October 24, 2026

The user confirmed that real in-game slot creation works, then reported that
The White Wave imported with green primary colors. Its public
[BakkesPlugins code](https://bakkesplugins.com/cars/36) requests FFFFFF primary
and FDFCFC accent for both teams. The decoder and saved design library already
had those values. This code leaves the underlying finishes inherited from the
saved car rather than specifying finish overrides.

## Cause and correction

Read-only inspection of game-written save data confirmed that LoadoutTeamPaint
uses ByteProperty with size 1 for TeamColorID, CustomColorID and Team. Its outer
StructProperty size excludes the encoded struct type name. The generic dict
serializer used by the old importer lost the byte types, wrote IntProperty
instead, and included the 21-byte type name in the struct size. Our parser could
roundtrip those values, while the game's loader disregarded them. The user's
post-game imported slot had its color/team defaults omitted again, consistent
with that fallback. No actual user save was written during this investigation.

The save bridge now writes these fields using the game's byte tags and size
rules, preserves unknown paint properties, fills omitted defaults, and writes
the blue/orange team identity explicitly. It also normalizes older incorrectly
typed imports when users explicitly save over their chosen slot. Finish IDs
remain IntProperty; export uses the authoritative TeamPaint finish fields when
the Products array has stale finish IDs.

Color allocation reuses matching accessible palette entries before appending a
row. It checks the 0–255 saved ID range, allowing existing colors even when the
custom-row list is full, and refuses new unreachable colors before committing.
It does not wrap IDs or overwrite existing palette boxes. Existing slot
transactions, revision checks, full backups and interrupted-import recovery
remain in use.

## Validation and delivery

- The old frozen helper reproduced the failure against an independent check of
  game-format struct sizes. Its previous dict roundtrip had appeared correct.
- 42 synthetic save, registry, discovery and recovery tests passed, including
  the White Wave RGB values, byte field tags and size 1, struct payload sizes,
  both team identities, distinct finishes, omitted defaults, old int-typed
  imports, stale finish arrays, accessible color reuse and byte-limit refusal.
- Native decoder contracts passed with the exact public White Wave v2 code,
  including FFFFFF/FDFCFC for both teams and inherited finishes. Existing v3/v4,
  paint and malformed-input contracts also passed.
- The freshly frozen helper passed real CLI garage import/export with checks
  of the byte and struct wire format. Frozen inventory preparation, three-cycle
  preset persistence and independent cleanup-watcher checks also passed.

Evidence, source snapshots and the previous helper/manifest are retained in
`build/preset-paint-fix/`. The complete local test folder remains
`release/2.5.1/RocketSwap-2.5.1-error-fixes/`. Its save bridge and repair
archive, plus source assets, are refreshed and hash-verified; the native app and
all earlier fixes are retained. There was no publication or installed game edit.

To correct an already imported design, close the game, open this updated full
folder, choose the affected existing Garage slot, and save the design into that
slot again. This rewrites the malformed color fields without adding a duplicate.
Then launch through RocketSwap and select the preset. In-game visual retest of
this specific color correction is still pending.
