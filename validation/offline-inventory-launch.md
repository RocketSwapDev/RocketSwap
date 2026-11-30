# Offline inventory launch fix — October 21, 2026

The active HTTP inbox created a live inventory session but never called
`RestoreRegisteredItemsAsync`. Only the legacy WebSocket path called it. Closed
game spawns saved selections in the registry, and launch depended entirely on
save preparation. An official inventory refresh could replace that prepared
cache. In addition, pre-inserting ordinary offline items in the save's known
inventory suppressed the first NEW ITEM reward reveal.

The HTTP inbox now starts the existing acknowledged delivery engine once per
game process/session capability. Registry instances retain their IDs and
paint/title attributes, use 64-item batches, and are deduplicated after game
acknowledgement. A new offline registration records `DeliveryPending: true`.
Prepared saves and legacy inventory-response injection exclude those records.
Only successful game ACKs clear the pending flag; timeouts and rejections retain
it. Confirmed selections remain eligible for cache/preset preparation. Session
cleanup still owns every local instance and preserves real inventory/progress.

Validation completed:

- Live delivery regression executable, including automatic 131-item HTTP offline
  launch in three batches, late ACK retry, same-game deduplication, automatic
  relaunch, rejection recovery, capability replacement, paint/title attributes
  and stable IDs. No explicit spawn request starts the offline replay.
- Thirteen save/session recovery tests, including pending rewards excluded from
  base/rotating saves, preparation after simulated ACK, cleanup, stable instance
  reuse, preserved credits/settings and exact save modification times.
- Two registry tests and four save-discovery tests.
- Rebuilt one-file SaveDataBridge executable: offline CLI registration, pending
  reward exclusion, cache after ACK, paints/titles, repeated preparation and
  cleanup against disposable fixtures.
- Rebuilt TitleProxyHost assembly: packaged inventory serialization, replay,
  session ownership and title regressions.

The complete Python discovery run also attempted ten preset tests that depend
on `tools/SaveDataBridge/preview-natural.save`. That fixture is absent from this
handoff; those tests could not run. Focused inventory tests all passed.

No installed game saves or game packages were modified by validation. The popup
has not been visually verified in Rocket League. A live acceptance pass should
close the game, queue a previously unspawned painted item, launch the current
2.5.0 application through RocketSwap, confirm the item and NEW ITEM reveal, then
restart to verify persistence and repeat a live spawn. Existing queues predating
the pending flag replay with their original IDs; their prior seen-state remains
whatever the old save recorded.

The current `assets/` helpers are updated. The original qa.1 `portable/` snapshot
is preserved. The runtime patch ZIP contains only the two changed helper files,
for an existing current 2.5.0 installation with the HTTP inbox support for game
build 10897. It is a local test patch, not a published application release.
