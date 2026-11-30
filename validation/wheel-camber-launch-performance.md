# Camber launch performance - October 22, 2026

The owner confirmed working Freeplay camber at 20 degrees, then reported slow
launches. The real preparation-timing.json recorded 82.888 seconds, no cache hits,
and 185 files: 183 car animation packages plus two underglow packages.

The original implementation used one cache entry for the complete file set,
keyed by both brightness and camber. A glow-setting change therefore invalidated
all car outputs. Cold body generation was sequential. The generic implementation
identity also changed whenever the frozen helper executable changed.

Changes:
- Separate per-body camber caches from the two-file underglow cache.
- Camber cache identity includes original source hash, decryption-key file hash,
  angle and the explicit static-patcher revision. Output algorithm changes MUST
  bump CAMBER_IMPLEMENTATION in appearance_cache.py. Glow changes do not affect it.
- Stage verified cache hits before scheduling misses. Build only uncached bodies
  with up to four Windows worker processes. Frozen multiprocessing initializes
  before the normal helper argument parser.
- Recognize the exact live-tested static v4 helper SHA256 and its old full-cache
  identity. Matching settings can migrate individual verified outputs. Neither
  failed mesh/VM implementation is eligible. Corrupt/missing entries rebuild.
- Preserve source/output digest checks, full builder roundtrips, verified backups,
  transactional journal, recovery watcher and exact original restoration.
- Record cached, rebuilt and migrated counts plus preparation duration/workers.

Packaged helper benchmark on disposable copies of all 185 original packages:

| Preparation case | Seconds | Cached files | Rebuilt bodies | Migrated files |
| --- | ---: | ---: | ---: | ---: |
| Cold, no cached outputs | 32.633 | 0 | 183 | 0 |
| Repeat launch | 4.582 | 185 | 0 | 0 |
| Existing user 20-degree cache | 7.340 | 185 | 0 | 185 |

These are preparation timings on this machine, not total game startup times.
The actual installed game files were not modified for the benchmark. All 185
files restored to their exact original hashes after each case. Raw evidence is
build/camber/launch-performance.json. The existing 20-degree cache used in the
migration case is the real cache produced by the previously accepted helper.

Verification: six cache/provenance/corruption tests; packaged two-body fixture
exercising cold parallel workers, repeat hits, glow brightness changes without
body rebuilds, angle changes without glow rebuilds, off/reset and recovery; full
185-file cold/warm/migration benchmark and exact original restoration; staged
runtime and season reward smoke checks.

The wheel animation patch itself is unchanged from the accepted static version.
No UI or computer-control test was required for this scheduling/cache change.
All supported cars remain prepared, retaining in-game body switching behavior.

Updated source assets and complete test build:
build/camber-recovery/bin/RocketSwap.exe with its adjacent assets.

## Selected-car mode (owner preference)

The owner selected the fastest single-car option after the all-car optimization.
Miscellaneous > Wheel Camber now has a searchable car selector and a scope
selector. Selected car is the default; Octane is the initial body. All supported
cars remains optional. Switching cars requires changing the selection and
relaunching. The choice persists alongside angle/brightness and survives reset.

Only the selected source is checked/built/journaled for camber. Other bodies are
not installed. Prior all-car journals are restored before preparing a selected
body. The legacy full-cache identity still recognizes the full source inventory,
so a selected body can reuse the previous verified all-car output.

Packaged selected-Octane + underglow benchmark (copies of game files):

| Case | Preparation seconds | Prepared files |
| --- | ---: | ---: |
| Cold | 10.707 | 3 |
| Repeat | 0.696 | 3 |
| Previous 20-degree cache | 0.898 | 3 |

Cold time includes rebuilding underglow. These are preparation times, not total
game startup. Full original restoration passed after every case. The package
regression also switched directly from all-car mode to default Octane and then
Backfire, verifying exactly one body journal entry, untouched unselected files,
cache reuse and exact recovery. Seven cache/selection tests and the native
settings/catalog contracts passed. Raw evidence: selected-launch-performance.json
in build/camber. The saved user setting was changed to selected-car mode while
preserving angle, brightness, underglow and any existing car selection.
