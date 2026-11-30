# Revised controller-driver isolation — October 25, 2026

## Actual retest and scope correction

The first controller-polling patch was incomplete. The user ran its exact
executable from `release/controller-polling-fix-20261025/RocketSwap-controller-fix/`.
At 15:16:23 EDT its process 27584 again faulted in `DINPUT.DLL+0x10ED8`, reading
inaccessible reserved memory. Matching symbols show:

```
tracker::Runtime::Impl::Run
  -> MagicRankOverlay::Sync
  -> ScoreboardVisible / ScoreboardHeld
  -> ControllerButtons / ReadHardware
  -> winmm!joyGetPosEx
  -> DINPUT.DLL invalid read
```

All three saved Magic Rank, Player Platforms and Scoreboard MMR overlays were
disabled. Their code evaluated controller state before checking that flag. The
saved scoreboard controller bind was 32 (Xbox View/Back), so it did not need
legacy joystick enumeration even if enabled. The original fix stopped the
Quick Chats caller, but serialization/caching alone could not prevent this
separate driver failure. The new source corrects the common input boundary.

## Revised behavior

- Disabled, inactive, empty-player and non-foreground scoreboard overlays do
  not sample controllers. Disabled/keyboard-only/unfocused Quick Chats retain
  their first-patch zero-poll behavior.
- Binding-specific requests use XInput only for unambiguous Xbox buttons and
  triggers, including the user's bind 32. Legacy native/PlayStation button IDs
  request legacy input. Existing D-pad IDs are shared between Xbox and legacy
  devices, so both sources remain supported for those binds and for explicit
  controller capture. No input mappings or user settings are rewritten.
- `RocketSwap.exe` no longer calls or imports `joyGetPosEx`/`joyGetNumDevs`.
  Those driver APIs are confined to the native `RocketSwap.ControllerHost.exe`
  beside it. CMake builds this dependency with the app and installs it into the
  portable root. No .NET/Python/controller driver dependency was added.
- Legacy reads are lazy and demand-driven. A private anonymous-pipe protocol
  carries a fixed 16-byte validated frame. Only the child's input/output handles
  are inherited. The app consumes an asynchronous snapshot without blocking on
  the driver. State expires after 100 ms; failure clears held buttons.
- The owned helper is stopped on timeout, protocol error, client shutdown or
  prolonged idle. Its first driver discovery has a 1.5-second deadline and later
  requests have 200 ms, entirely off the caller thread. Restart retries back off
  from 500 ms to eight seconds and stale demand cannot launch a helper after the
  consumer goes idle. Child process crashes cannot corrupt the app's address
  space through these driver calls. Legacy shortcuts can temporarily be
  unavailable while the helper is offline; Xbox/keyboard paths remain usable.

No SEH wrapper swallows a corrupted in-process driver exception. Controller
drivers, JoyToKey, Steam, Windhawk settings, game files, title transport and
authorization policy are unchanged. This is fault containment and demand/routing
correction, not a claim that the underlying Windows/device bug was repaired.

## Verification

Six native contracts pass with isolated fixtures and no real driver polling or
user input:

1. Controller routing/cache/shortcut semantics, including zero legacy requests
   for Xbox bindings, preserved mixed-device D-pad/native bindings, empty
   bindings, concurrent sampling, disconnects and fresh-press handling.
2. The actual Quick Chats worker regression: zero reads in disabled,
   keyboard-only and non-foreground scenarios.
3. Existing Xbox/trigger/legacy button/POV decoding.
4. Existing Quick Chats settings, Unicode send requests, cooldown and
   cancellation, with hooks and input replaced by fixture APIs.
5. A real disposable child-process protocol fixture. Forced child termination
   with access-violation exit status, hangs, malformed/truncated replies and a
   missing binary leave the parent alive. Snapshot calls remain under 100 ms,
   held state releases after a child fault, failure retries are bounded and owned
   helpers do not survive client destruction. This does not assert that real
   driver hardware has passed acceptance.
6. Existing scoreboard/overlay persistence, display policy and ratings tests.

Binary import checks prove the shipping main app has no legacy joystick entry
points, while the shipping controller host contains `joyGetPosEx`. Earlier
packaged rank-art checks remain applicable: all assets were unchanged and
15,477 runtime files were SHA-256 compared against the snapshot's current
release when assembling this revision. No broad helper/runtime rebuild or live
game test was performed. Real-match stability remains pending.

## Runnable package and retained evidence

Use `release/controller-isolation-fix-20261025/RocketSwap-controller-isolation/`.
`release/START HERE.txt` points here. The earlier test folder remains for evidence;
it is superseded. Run `Start heap trace.cmd` in the new folder for the next
controlled test, keeping titles ON and the current Windhawk exclusion unchanged.
Its optional tracer is matched to the new executable, traces only the main app,
makes no registry changes and uploads nothing. Heap tracing changes timing and
memory usage. Captures contain private memory and require analysis; a first-
chance exception alone is not proof of a crash cause.

The existing native version/access identity remains 2.5.1 in this user-selected
`v.2.6.0  Rocketswap` snapshot. Nothing was committed, pushed or published.

New executable SHA-256:
`904a00099d8ed40804e897aba9805cd87dccf702c695fd8dd4b70a2a5d7a2913`.

New controller host SHA-256:
`91177eabcb13d3d36956b5aeb8146a91ae54e42a289e4f301396ff1bc3f3e390`.

Evidence is under `build/controller-polling-fix-20261025/`:

- `fixed-build-crash.log`: actual retest stack and thread context.
- `before-helper-isolation/`: previous app and PDB preserved for that dump.
- `native/bin/`: new application, controller host and matching symbols.
- `isolation-build-final.log`, `isolation-tests-final.log`: successful checks.
- `isolation-package-verification.json`: new package and matching hashes.
- `package-isolation.py`: independent full runtime assembly and verification.

Real retest dumps remain outside the repository under the user's AppData
Diagnostics directory, beginning `heap-20261025-190937-7592-`.
