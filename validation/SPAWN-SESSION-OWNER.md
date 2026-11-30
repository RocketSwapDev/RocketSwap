# Spawned-item reliability investigation — October 21, 2026

The user reported spawned items appearing in online matches about one in four
times, in both public 2.5.0 and private qa.2. A confirmed cleanup ownership defect
was found and corrected locally; the frequency and full multiplayer fix have not
been independently reproduced in live games.

Observed in the affected game session: 431 RocketSwap inventory polls targeted
the official api.rlpp.psynet.gg endpoint and received HTTP 405. The local catalog
HTTPS listener remained active, but the real Windows hosts file had no PsyNet
mapping. The native inventory delivery counters were from an older session.
The actual cached BattleCars JSON had the official RPC host and no owning-client
restoration entries for equipped products 4284, 32, 363 or 12287.
Both inbox routing and owner-only replicated-loadout restoration rules depend
on the local catalog being loaded; those protections were absent in this run.

RocketSwap started at 17:07:14, its title-proxy watcher at 17:07:20, shared hosts
state was rewritten at 17:07:37, and Rocket League started at 17:07:47 (Toronto).
That timeline fits a retired watchdog's 20-second exit grace period during a
version handoff. The log/metadata do not identify the exact process that wrote
hosts, so attributing that write to a particular watcher remains an inference.

The actual old Stop and CleanupStale method bodies reproduced destructive
cleanup while a simulated newer session owned the fixture state. The corrected
method bodies preserved that newer owner and still cleaned an unowned orphan.
Real separate-process and forced fixture-crash tests verified OS lease recovery.
The protected packaged runtime passed those ownership and item/title/inventory
contracts. No test modified Windows hosts, certificates or installed game files.

The fix holds a file-backed exclusive session lease throughout active catalog
use, and requires the same lease for passive Stop, stale cleanup and orphaned
redirect recovery. It also checks for legacy listeners and prevents passive
parser/menu helper exits from invoking global cleanup. Cross-thread shutdown is
supported. Official WebSocket/authentication behavior is unchanged.

Test executable: build/spawn-session-owner/client/bin/RocketSwap.exe
Complete ZIP: build/spawn-session-owner/RocketSwap-Spawn-Session-Fix.zip
Evidence, hashes and tests: build/spawn-session-owner/verification.json,
diagnostic-evidence.json and cleanup-verification.json. Source snapshot and
guarded rollback: rollback/spawn-session-owner-2026-10-21.

Close older app/game normally and wait 25 seconds once, so existing pre-fix
watchers can retire. Then launch the complete new folder and test several online
matches/goal respawns. Published public/qa.2 builds
remain untouched. The earlier separate RocketSwap crash remains undiagnosed.
