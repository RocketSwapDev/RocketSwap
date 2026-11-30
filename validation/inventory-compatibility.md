# Local item spawning after build 10897

The error came from the temporary compatibility guard in SpawnLiveItems. The former live transport redirected the authenticated persistent WebSocket; retaining that redirect broke online access after build 10897. Removing the guard alone would still leave no connected live inventory session.

The replacement uses the existing HTTP messenger as a separate, local reward inbox. A one-second timer starts after the official WebSocket connects. It makes a small authenticated local poll through the existing catalog HTTP route. Local Reward/RewardResult messages enter the normal service provider and inventory/reveal handlers. Only RSLocal_ acknowledgements use the inbox. Official authentication, URL validation, TLS, WebSocket routing, keepalive and other service messages retain their original behavior.

Every launch gets a fresh inbox capability. The app validates it and the running game before serving a frame. No local request is forwarded to the official backend. The existing stable item IDs, registry recovery, 64-item batches, game ACKs and bounded retries remain in use. The next batch can ride on an ACK response; idle polling stays at one request per second. Success requires a game acknowledgement, and a rejected reward remains an error.

The ProjectX patch changes four original objects (connection class/function map, timer startup, timer disposal, and local ACK routing) and populates two verified empty records. Original export/name/import counts remain unchanged. Every reference to these records was checked against the live serialized export ranges; matching stale payload and NetIndex bytes are not object references. An independent decompiler verified the resulting functions and branches. The normal journal/watchdog restores the exact original ProjectX package.

Validation: pure in-memory HTTP exchange tests cover missing capability, absent game, 65-item batching, piggybacked batch responses, ACK-before-success, duplicate suppression, rejection and stable retry/relaunch IDs. Existing delivery, title and painted-item regression tests pass. The packaged helper passed cold/warm eight-package preparation and exact restoration on isolated copies. Warm file preparation measured 21.178 seconds, including 0.532 seconds for the new inbox. No installed game files were changed by these offline tests.

The owner subsequently confirmed that all features, including live item spawning, work in game.
