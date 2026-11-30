# RS-S02, RS-S05 and RS-H01 — November 6, 2026

Work is confined to `RS-V2.6.1`, copied in full from `storm new pfp` at the
owner's request. Before editing, all 127,357 copied files (31,169,708,188 bytes)
were SHA-256 compared with the original. The complete initial inventory is in
`RS-V2.6.1-copy-manifest.json`; the final original-folder recheck is recorded in
`RS-V2.6.1-original-verification.json`.

## Findings and fixes

### RS-S02: valid engine strings rejected as UTF-8

The report records `active_profile -> property_decode -> UnicodeDecodeError`,
with `operation=read_ue3`. The shared parser decoded positive-length FString
bytes strictly as UTF-8. An engine-encoded accented name such as `Andr` followed
by byte `E9` reproduces this exact chain, including failure of automatic profile
selection. The serializer also wrote all strings as UTF-8, which is not the
engine archive contract.

Positive-length strings now widen each byte using Latin-1; negative-length
strings decode UTF-16/UCS-2 code units without discarding isolated surrogates.
The serializer emits matching 8-bit or negative-length UTF-16 strings. This
matches Epic's description of [archived engine strings](https://dev.epicgames.com/documentation/en-us/unreal-engine/character-encoding-in-unreal-engine).
Length limits, terminators, CRC, table/reference validation, stable snapshots,
commit revalidation and backups remain enforced. Mutation tests verify that
the original encoded name property survives preparation and cleanup byte-for-byte.

This reproduces a defect consistent with the report. The affected user's actual
save bytes were not supplied, so their particular string has not been verified.
Existing UTF-8-looking byte pairs are interpreted as the engine's two 8-bit
characters; no guessed recoding of old files or player names is performed.

### RS-S05: permanently required historical filenames

Every per-file ownership entry, including `state=cleaned`, was unconditionally
added to the required cleanup list. Deleting a formerly managed save reproduced
the report's `required_recovery_target -> snapshot -> FileNotFoundError` and
blocked cleanup of otherwise valid remaining saves.

Automatic cleanup now defers a confirmed absent file only when its save
directory is still accessible. It retains the full ownership entry and backups,
does not recreate the missing file, and continues cleaning existing targets.
A returning cloud/cache generation is still cleaned, including after all global
selection/session records have been removed. A missing directory, a locked or
unsupported existing save, conflicting ownership, and an explicit missing
diagnostic target remain failures. A pending preset-import rollback uses its
separate journal and is unchanged.

The report proves that the file was missing; it does not establish whether the
game, cloud sync, a moved installation or manual removal caused that absence.

### RS-H01: bind failures misclassified; accepted sockets outlive shutdown

The reported `Local port 443 is already owned by another proxy session` came
from a probe that returned true for **every** SocketException. It did not retain
the native error or establish that another proxy existed. Separately, shutdown
stopped only the listener: accepted TCP/TLS clients could remain alive. The
accept loop also obtained its listener/cancellation from mutable static fields,
allowing an old loop to observe a later startup's state.

`CatalogTcpServer` now reserves the actual exclusive loopback listener before
shared hosts/trust cleanup and retains it through startup. Each server instance
owns its token and accepted clients; shutdown closes accepted sockets even if
a handler has not finished. A short bounded retry handles bind failures when
the OS reports no listening service. Failures retain their SocketError and native
code; listener enumeration distinguishes an observed listening service from a
Windows denial. An unavailable listener query never proves a port is free.

The bridge supplies fixed public recovery advice separately from the technical
exception chain. The native app displays that advice instead of always saying
to restart. Existing cross-process leases, running-game guards, exclusive binding,
certificate validation and protection of another session's redirect remain.

An actual other service using 443 still prevents startup. This change does not
terminate that service, take its endpoint or alter Windows port reservations.
The original report lacks the native socket error/owner; the affected PC still
needs a retest to distinguish a real external conflict from the fixed failure modes.

## Verification

- New save regressions failed on the copied baseline, then passed with the fix.
- All 82 self-contained save-bridge unit tests pass, including invalid/corrupt
  saves, locked targets, profile selection, mutations and session recovery.
- The full 94-test discovery also contains 10 older `test_car_preset` tests
  requiring the absent `preview-natural.save`; those fail during fixture setup.
  Two additional tests in that module were skipped because their optional
  frozen-helper setting was not requested. These are not counted as passes.
- Fresh PyInstaller one-file helper passes the new diagnostic regression plus
  the existing frozen profile and inventory suites, using only temporary saves.
- New listener integration tests pass 12 accepted-client/stop/rebind cycles,
  exclusive and wildcard conflict checks, and Windows error classification.
- Existing managed startup, session-lease, transport and production recovery
  tests pass. Recovery refuses occupied 443/8025 while retaining the listener
  and leaving the hosts file and title certificate marker unchanged.
- Self-contained title helper builds/publishes successfully. Existing nullable
  warnings remain; the new listener source produces no build warnings.
- Native Release app, compatibility launcher, controller host and update
  bootstrap build successfully, with file/product version **2.6.1**. Public-error
  privacy tests and launch/rollback contracts pass.
- Build logs and prior helper backups are under `build/diagnostic261`.

The local VS 2026 installation initially failed its compiler check with C1902
(program database manager mismatch). Configuring this new build directory with
`-DCMAKE_POLICY_DEFAULT_CMP0141=NEW -DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded`
resolved that local toolchain issue without changing project build flags.

## Local test build

`release/2.6.1/RocketSwap-2.6.1-local-test/RocketSwap.exe`

This folder retains the previous public no-rainbow build's other runtime assets
and updater, and contains the fresh 2.6.1 native binaries and fixed save/title
helpers. Its repair archive is regenerated and verified against its runtime.
The source `assets` helpers and repair archive are refreshed too. Older copied
release folders are historical baselines and do not contain these fixes.

The initial fix build contained 15,519 files (2,523,400,126 bytes). The current
folder is individually hashed in `RS-V2.6.1-local-build.json`, refreshed after
the [November 6 catalog update](catalog-refresh-20261106.md). Its native binaries and all freshly
published title/save helper files match their build outputs. Both refreshed
repair archives were verified against all 4,459 corresponding helper files.
Packaged Windows-binary validation and season-reward smoke checks also pass.

No release was published, no server was deployed, and no game was launched.
Affected-user saves and a real port-conflict PC remain necessary for live
acceptance; the diagnostic JSON files alone cannot provide that acceptance.
