# Empty community preset slots — October 25, 2026

The user reported that
[Squishy Muffinz fennec 2021, car 570](https://bakkesplugins.com/cars/570) retained
their previous decal. Its v3 code supplies a Fennec, Black Dieci, Gold Rush, both
Anodized Pearl finishes, Atomizer and D58612/F50BD8 colors. It omits the decal.
The [public encoder](https://github.com/bakkesmodorg/BakkesModLoadoutLib/blob/master/BakkesModLoadoutLib/BakkesModLoadoutLib.cpp)
skips entries whose product ID is zero, so empty items are absent from the code.

## Correction

The Garage importer had inherited every omitted slot from the donor saved car.
For standalone shared Garage designs it now initializes omitted optional slots
to product 0 / paint 0: decal, antenna, topper, engine audio, trail, goal explosion
and anthem. Explicit products and paints then override those defaults on the
correct team. Both same-team and separate-team codes follow that rule. Missing
required parts (body/wheels/boost/finishes) and colors without an override still
use the saved car. Full RocketSwap RS1/RS2 codes retain their explicit contents.

The preview always includes a Decal row, showing None for an empty decal, while
keeping other empty rows hidden. Its inheritance caption now describes only
required parts and colors, rather than implying that missing accessories carry
over. The clean layout and prior color serialization fix remain included.

A second reproduced issue could restore an old local decal on the next launch:
after cleanup, its saved recovery fingerprint can match an intentionally empty
replacement. Explicit slot imports now discard remembered replay entries only
for the loadouts they actually replace, across the affected rotating save files.
Unrelated loadouts and profiles remain recorded. Both the recovery ledger and
its backup are included in the existing pending import transaction, so an
interrupted import restores those prior choices along with its saves/settings.

## Validation

- Both regressions failed before the correction: the exact public code retained
  a seeded donor decal, and a targeted replacement replayed product 4434 after
  session preparation.
- Native contracts pass for the exact car 570 code against a fully accessorized
  donor, both teams, empty optional slots, specified items/paints/colors/finishes,
  and RS roundtrip. Separate-team v2/v3/v4 fixtures retain an explicitly supplied
  decal on one team while clearing the omitted decal on the other. Existing
  White Wave, car 511 and upstream fixtures remain passing.
- 45 synthetic save, registry, discovery and recovery tests pass, including stale
  decal replay refusal, preservation of unrelated replay choices, and interrupted
  explicit-clear rollback restoring both ledger copies.
- The native decoder emits the actual resolved car 570 fixture to JSON. The
  freshly packaged helper imports that output into a disposable save whose donor
  has a decal and other accessories. Both product and instance ID fields clear
  on both teams; colors/finishes and empty slots survive two cleanup/relaunch
  cycles, while an unrelated decal remains. A deliberately fingerprint-matching
  empty replacement also stays empty on the next launch.
- Existing packaged garage, inventory, three-cycle persistence and independent
  watcher tests pass. Seven mouse-driven UI flow checks also pass. A render of
  car 570 shows Decal: None, Black Dieci, both Anodized Pearl finishes and the
  decoded colors, using the actual compiled PresetsPage with isolated services.

Evidence, pre-change sources/binaries, the native-decoded fixture, build logs,
render and scripts are in `build/preset-empty-slots/`. No actual user save,
settings, installed game package or system clipboard was changed in validation.

## Delivery and retry

The app, save bridge and verified repair archive are refreshed in the same full
local folder: `release/2.5.1/RocketSwap-2.5.1-error-fixes/`. Source assets
contain the same helper and matching repair archive for future builds. All
previous fixes are retained. No release was published or uploaded.

Already saved library entries contain their old resolved items. Re-import the
original BakkesPlugins code to get the corrected empty slots, then explicitly
save it over the affected existing Garage slot with Rocket League closed. The
new preview should show Decal: None. Live game appearance retest is pending.
