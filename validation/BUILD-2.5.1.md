# Public v2.5.1 rebuilt â€” October 22, 2026

Ready-to-run folder: `release/2.5.1/RocketSwap-2.5.1/`

Launch `RocketSwap.exe` from that folder with its complete adjacent assets.
The `Rocket Swap.exe` compatibility launcher, update bootstrap and updater are
also included. This is the public build, with no private build descriptor.

ZIP: `release/2.5.1/rocketswap.zip`

ZIP SHA-256: `94ba4b933422b6a8e48adc2fba31f0fce0bd1fa85c37ae29b3f5f73b13d5a1f8`

ZIP bytes: 1,751,521,138; files: 15,486.

The base CMake project version is now 2.5.1 and its private default is empty.
The built executable's ProductVersion and FileVersion both report 2.5.1. This
build is unsigned; no code-signing certificate was supplied or security policy
changed. Windows Application Control restrictions cannot be bypassed by this build.

The native client and both native launchers were compiled in x64 Release mode.
Reviewed runtime helpers from this snapshot were retained; staged first-party
managed assemblies were protected before their final packaged tests. This step
did not rebuild every feature helper or rerun the entire development suite;
the absent natural-save preset fixture remains a limitation of this handoff.

Verification completed:

- Six native contract executables: launch rollback, scoreboard persistence,
  menu revisions, public error/privacy mapping, game folders and saved underglow
  brightness settings.
- Runtime Windows-binary/header checks and frozen reward smoke tests.
- All scoreboard/Magic Rank art and three packaged menu revisions.
- Protected reward serialization, spawned item/title refresh and replay,
  stable IDs, local account scope and unchanged opponent/owned titles.
- Protected session ownership, cross-process handoff and fixture crash recovery.
- Final protected HTTP inbox: token and no-game refusal, automatic 131-item
  offline replay, ACK-before-commit, timeout retry with stable IDs, new-session
  replay, rejection and reconnect recovery. No real listener was started.
- Final frozen save helper: isolated prepare/repeat/cleanup, offline CLI queue,
  pending-reward exclusion and cache after simulated ACK.
- Repair archive rebuilt after protection; all 4,475 helper files were read and
  verified against the staged runtime.
- Source/debug/private-material exclusion audit.
- Defender custom scan of the completed payload: no threats found.
- Every ZIP entry read back and SHA-256 verified against the final folder manifest.

Real user saves and installed game packages were not modified. The application
was not launched for a real match. Affected-user launch, offline item reveals and
visual underglow acceptance are still pending.

Evidence: `release/2.5.1/release-verification.json` and
`build/rebuild-2.5.1/` (native, packaged-contract, scan and ZIP logs; file hashes).

The previous CMake file and before/after hashes are saved under
`build/rebuild-2.5.1/backups/`. Older versions in the other project folders were
left in place. No public release upload, commit or push was performed. Changelog
entries remain Unreleased until publication.

Name helper follow-up: the missing certificate ownership-marker startup case is fixed.
See `validation/NAME-HELPER-LAUNCH-FIX.md` for reproduction and protected-runtime tests.

