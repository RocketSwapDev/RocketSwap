# Underglow brightness slider — October 21, 2026

Miscellaneous > Underglow now has a saved Brightness slider below the enable
toggle. The range is 0–200% in 1% steps. 100% retains the previous intensity;
0% sets light intensity to zero, and 200% doubles the original light intensity.
The slider is disabled while underglow is off,
and toggling underglow retains the chosen brightness. The panel explains that
changes apply to garage and match lighting on the next RocketSwap launch.

`Profiles/native-underglow.json` retains its existing version and enabled field
and adds an optional numeric `brightness` percentage. Missing values default to
100, preserving existing settings. The application saves bounded finite values;
the helper rejects invalid/non-finite types and clamps finite percentages.

The native underglow builder scales the original intensity of 10.0 by the saved
percentage in both preview and gameplay light calls. Existing color/mode state,
local-player ownership checks, off branches, light radius and original-file
recovery remain in place. Brightness participates in the preparation-cache key,
so a changed value cannot reuse a differently lit package.

The native application and frozen native appearance runtime are rebuilt in the
complete local release at `release/2.5.0/RocketSwap-2.5.0/RocketSwap.exe`. Current
source assets contain the matching rebuilt helper. The repair archive and public
portable manifests are refreshed. Earlier inventory, menu and recovery fixes
remain included. Previous release application/runtime/archive bytes are retained
under `build/underglow-brightness-fix/previous-release/`.
The subsequent 200% extension and its previous-release backup are under
`build/underglow-brightness-200/`.

Validation:

- Native Release compilation and actual C++ settings contracts: missing/legacy
  settings, persistence, toggle retention, out-of-range values and rejection of
  non-finite values. The test redirects its settings to its own temporary folder.
- Three Python settings checks and four existing cache integrity checks pass.
- The rebuilt frozen helper prepared copies of current stock packages at 25%,
  repeated 25%, 0%, 100% and a legacy config without brightness. Actual compiled
  preview calls contain the corresponding intensities for both teams. The
  gameplay bytecode VM confirms the selected intensity on the owned car,
  including before pawn replication, while remote cars and disabled modes stay
  dark. Each run restores both original package hashes exactly.
- Repeated 25% and legacy/default 100% reuse both verified cached packages;
  brightness changes rebuild them. Initial builds took about 10 seconds and
  cached preparation under one second on this machine.
- The extension to 200% adds saved-value coverage at 150%, preserves 100% for
  legacy settings, and checks the 200% upper bound. The rebuilt frozen helper is
  exercised at 0%, 100%, legacy default, 150%, repeated 150% and 200%; the final
  packaged helper is separately exercised at 200%. Actual preview and gameplay
  calls receive intensity 15.0 at 150% and 20.0 at 200%, with the same ownership,
  cache and exact restoration checks.
- The final packaged helper is separately exercised at 50%, including compiled
  preview/gameplay intensity and exact two-file cleanup in the initial build.
  The latest build repeats that packaged check at 200%. All packaged runtime
  files match the tested helper build byte-for-byte. The matching repair archive
  verifies every helper, and the final folder/manifests are audited.

Evidence is under `build/underglow-brightness-fix/`, including
`brightness-validation.json`, `packaged-brightness-validation.json`, test logs,
`release-update.log` and `release-folder-verification.json`.
The latest 200% release evidence and test logs are under
`build/underglow-brightness-200/`.

No installed game files or user settings were changed by validation. The game
was not launched. Visual intensity and slider interaction still need the user's
live acceptance test. Nothing was published or uploaded.
