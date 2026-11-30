# Controller polling crash-path fix — October 25, 2026

**First-build acceptance failed.** At 15:16 EDT the same DirectInput fault was
reproduced through a disabled scoreboard overlay. This report describes the
initial patch; use `controller-driver-isolation.md` and the revised local build
for the completed follow-up. The initial package is retained as evidence.

Implemented only in the user-selected `v.2.6.0  Rocketswap` snapshot. The folder
label differs from its existing native version/access identity, 2.5.1; that
identity and authorization behavior were preserved. No old snapshot, installed
app, user profile, device driver or game package was modified. No commit, push,
upload or deployment was performed.

## Problem and resulting behavior

The user's full-page-heap capture at 13:30 EDT recorded an invalid read inside
Windows DirectInput, called through `winmm!joyGetPosEx`,
`rs::backend::ControllerButtons` and Quick Chats' background worker. Quick Chats
was disabled and had no enabled controller binds, yet its worker polled all
XInput and legacy joystick devices every eight milliseconds. The archived
matching-symbol stack and earlier investigation remain outside the repository:
a local investigation folder (not kept).

Quick Chats now requests a controller sample only when it is enabled, Rocket
League is the foreground window and an enabled, nonempty controller message
exists. Keyboard-only, disabled, empty and unfocused configurations do not enter
the hardware path. Focus/enable resumption establishes a baseline, requiring a
fresh press instead of sending a chat from an already held button or chord.

The public sampler moved from an inline function to one implementation shared
by Quick Chats, tracker and binding-capture UI. A mutex serializes the entire
hardware read and an eight-millisecond cache shares nearby requests. This
prevents those consumers from simultaneously entering legacy joystick code.
Device counts are sampled once per read. Button, trigger, legacy button and POV
decoding are preserved; a disconnected sample releases the prior state.

The scoreboard path skips controller reads when its controller binding is zero.
The app enables keyboard navigation only, so ImGui's unused independent XInput
poller is disabled at compile time. RocketSwap's explicit controller shortcut
and capture APIs remain available. Rocket League controller input is unchanged.

These changes remove the demonstrated unnecessary polling and overlapping app
calls. The offending driver read does not by itself establish who originally
damaged memory or prove that all earlier allocator crashes share this cause.
No native access violation is swallowed to continue with potentially damaged
state. Hardware acceptance and real-match stability still require a user run.

## Reproduction and validation

Before editing production source, the real Quick Chats worker regression
recorded nine controller requests across nine fixture iterations while disabled
and failed. The test replaces foreground-window/input/hook APIs and controller
reads, uses no real devices, and sends no input. After the fix it passes with
zero reads in disabled, keyboard-only and non-game scenarios.

The fixed x64 Release application and five native contract executables passed:

- Real Quick Chats worker: zero controller requests in the inactive cases.
- Polling policy: enabled controller presses, chords, hold suppression,
  foreground/enable rearming, disabled rows, empty messages and keyboard-only
  cases; shared cache timing/copy isolation, disconnect release and twelve
  concurrent consumers producing one serialized hardware read.
- Existing controller decoding: Xbox masks/triggers, all 32 legacy buttons,
  diagonal POV and release.
- Existing Quick Chats: settings persistence, duplicate/invalid rejection,
  keyboard/controller/channels, Unicode send requests, cooldown and
  cancellation. Real hooks, foreground reads, key state and SendInput are
  replaced by fixture APIs so no user input/settings are touched.
- Existing scoreboard/overlay contracts: display policy, exporter migration,
  offline/partial results, persistence, fallback ratings and peaks.

The packaged 23 rank images, 23 tier emblems, eight division textures and license
also passed the snapshot's existing artwork checks. Native compilation linked
every caller against the shared sampler. `git diff --check` with CR-at-EOL
handling passes. These are source/package checks, not a live driver/game test.

## Local runnable package

`release/controller-polling-fix-20261025/RocketSwap-controller-fix/RocketSwap.exe`

This is a separate complete folder. All 15,477 runtime asset files, including
nested runtime/repair archives, were compared by SHA-256 against the existing
snapshot release. Only the app and local test/trace metadata differ. The
inherited package manifest retains previous feature metadata and records the
new app hash and pending controller-crash acceptance.

Fixed executable SHA-256:
`734645b35289d4063e9a41f861b3247e6ac2da924601d4da23254be5d8e19ff8`.

Matching PDB remains in
`build/controller-polling-fix-20261025/native/bin/RocketSwap.pdb`.

The folder also includes `Start heap trace.cmd`, using the previously validated
process-only debugger matched to this executable. Use it for the next comparison
with titles ON and the existing Windhawk exclusion unchanged. It traces only
RocketSwap, makes no persistent Windows/registry changes, and writes private
local captures under `%LOCALAPPDATA%/RocketSwapRS/Diagnostics/heap-*`. It does
not debug Rocket League or upload dumps. First-chance captures require analysis
and do not automatically identify a root cause. Page heap can increase the
app's memory use and reduce its speed.

Sources, old-source backups, failing baseline log, successful build/test logs,
matching symbols and package verification are retained under
`build/controller-polling-fix-20261025/`. Rebuild using `build.ps1`; the optional
trace packaging script references the retained local diagnostic archive. Normal
application compilation does not depend on that archive.
