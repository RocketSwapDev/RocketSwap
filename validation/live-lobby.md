## Neutral body-template preparation restored - November 26

Revision 21 real-game logs verify angle and flag read-back on all four controls
while the user still sees straight wheels. The store/ownership explanations
were insufficient. Rendering is still not verified working.

Compared the live preparation path with the earlier body preparation: live
mode forces camber=0 and therefore never prepares car animation templates.
Revision 22 restores neutral, rotation-enabled templates for all installed,
hash-verified supported bodies. The templates keep zero effective rotation;
only local runtime callbacks supply an angle. Dynamic callback generation
still receives camber=0, avoiding overlap with the older fixed-angle callbacks.
The body cache uses a constant preparation value independent of slider angle,
so changing the angle does not rebuild body packages. Existing parallel cache,
source validation, backups and journal recovery are reused.

35 focused tests pass. The frozen regression now includes Fennec, verifies its
prepared file changes, verifies reuse across angle changes and exact restoration.
The test uses a separate stock fixture assembled from verified recovery backups
and read-only Core/Engine/body copies, so the running game is not its source.
Frozen Fennec preparation, cache reuse across angle changes, generated callbacks
and exact restoration passed. Candidate runtime: build/camber-template-runtime.
The user closed app/game; source and release helpers are installed and all
copied files hash-verified. Rendering still requires live confirmation.

## Camber whole-rotation revision - November 26

The diagnostic game log confirms the menu mesh, instance AnimTree and all four
suspension controls resolve successfully. Every ownership guard passes at
45 degrees. Previous conclusions that guards skipped the update were incorrect.
The diagnostic written marker proved statement execution, not property value.

Revision 21 assigns the whole contextual BoneRotation using MakeRotator,
preserving pitch/yaw, instead of assigning a nested Roll expression. This
matches the working static callback's whole-property destination. Read-back
checks report actual angle/flag agreement or mismatch in the game log.
The mock now allows contextual struct values to be copies, instead of granting
all struct expressions direct writable references. All 28 related tests pass with the refined mock.
The revised helper is built under build/camber-rotation-runtime and copied to
both assets and the local release; every copied runtime file was hash-verified. Visual behavior is
not yet confirmed; this is a targeted correction, not a verified success.

## Live camber regression under investigation - November 26

User reports the previous wheel-control change still renders straight wheels.
The real Launch.log records live values including 22, 25, 34, 44 and 45 on the
local menu preview, followed by lobby-appearance-applied-v3. This confirms
transport, but not that control ownership guards passed or rotation was written.

A diagnostic runtime is staged in the local release folder. Cache revision 20
and RSCamber log entries expose mesh, animation tree, tree outer, each control,
control outer, and completed writes. The app currently acknowledges a command
even when camber guards skip it. Do not treat that ACK as visual verification.
Desktop automation could not operate the Run dialog (geometry unavailable).
The user was asked to launch the diagnostic build and change the lobby angle.
Diagnostic frozen-helper preparation/cache/recovery passed on disposable files.
Its final installed-source hash assertion failed while a new real preparation
session appeared at 00:29:05; concurrent installed-package activity invalidates
that read-only stability assertion. The test writes only its disposable copies.
Source assets and Repair archive still contain the preceding runtime; the
diagnostic release-folder helper is temporary and not a published release.

## Wheel camber live control correction - November 26

Live camber now writes the four per-instance suspension rotation controls,
using the additive component-space rotation of the launch-time implementation.
It no longer relies on wheel attachment RelativeRotation. Mesh/tree/control
ownership guards protect shared assets. Pitch/yaw are preserved; missing
controls are skipped. Garage animation-tree rebuilds reapply the saved angle.
Lobby-only acceptance and local gameplay ownership guards remain in place.
No tick hook or additional polling timer was added. Cache revision is 19.

Twelve appearance regressions pass, including repeated angle edits, zero/reset,
match deferral, respawn carryover, missing controls, shared asset protection,
and garage animation rebuilds. Sixteen lobby, prior local camber, and cache
regressions also pass. The rebuilt frozen helper also passes isolated cold/cached preparation,
changed-angle invalidation, generated-function comparison and exact recovery.
Installed game files were unchanged. Both source assets and the local release
runtime were refreshed and hash-verified; the previous release helper is in
build/camber-live-before. Real rendering and frame times remain unverified.

# Live lobby switching — November 25, 2026

## Current: appearance v3 loader correction (November 25)

The recent RocketSwap launches abort during package loading with `Bad expr
token 68` (latest failing backup: 22:19:07). The subsequent normal launch runs
through shutdown. The v3 camber generator omitted the flag byte between the
FindStruct array expression and its two-byte argument skip. The engine's
SerializeExpr implementation (RocketLeague.exe RVA 0x3ea03a) consumes that byte;
the stock UISavedValues_TA.Get contains it. The omission shifts decoding into
the Component FName. The old Python decoder/validator duplicated the omission.

The generator now emits the stock layout; both decoders require its flag.
A stock-bytecode regression accepts the corrected expression and rejects the
previous malformed form. Appearance cache revision 18 rejects old prepared
outputs. First bridge synchronization also resets preview materials, covering
preferences disabled after launch preparation but before the first reply.

Current v3 behavior: solid headlight/trim colors and camber edits update the
local menu preview; only menu commands update the saved appearance snapshot.
Local gameplay initialization and respawns reuse that snapshot. Pending desktop
edits wait until the menu returns. Remote cars and shared materials are guarded.
There are no new frame hooks or polling timers. Rainbow trim retains its
existing launch-time preparation and is still labelled as requiring a relaunch.

Validation: 35 focused Python tests and the actual AS3 reader tests pass,
including all three appearance values across repeated respawns and match
deferral. The rebuilt frozen helper passes active-settings cold preparation,
cached relaunch, changed-angle invalidation, byte-for-byte generated-function
comparison and exact original-file restoration on disposable game copies.
The installed game was read for fixtures and was not modified. Five HTTP bridge
tests cannot connect to localhost in this sandbox (WinError 10013); their
network behavior is unverified here. Real game startup, rendering and frame
times still require live acceptance; package/VM checks do not prove them.

Updated deliverable: `release/2.6.7/RocketSwap-2.6.7` and its Repair archive.
The preceding runtime is retained in
`build/live-appearance-check/before-loader-fix/RocketSwap.NativeAvatar`.
Build/test logs: `build/live-appearance-check/loader-fix-*.log`.
Nothing was published. Earlier “current shipping behavior” sections below are
historical and superseded by this section.

## Package-loader recovery — current shipping behavior

The next real launch aborted while loading TAGame.upk, before the UI appeared:
Bad name index 976374607/54714. The invalid index is ASCII bytes "OK2:", part of
the v2 read-only probe's string. The generator used native opcode 0x70 for
string concatenation. Reading the installed Core.upk's serialized function
metadata confirms Object.Concat_StrStr has native index 0xF8; Core has no
function declaring native index 0x70. The prototype's mocked decoder accepted
the wrong opcode, and encryption roundtrips did not validate engine bytecode.

The entire appearance instruction block is excluded again, as are the server
payload and compiled AS3 dispatch. The unsafe generator is removed. Native
opcode 0x70 is rejected by the builder, with a metadata-backed regression test.
Saved enabled preferences cannot arm the removed bridge. Shipping appearance
controls accurately say launch-time application. Lobby arena switching remains.

Recovery had already restored the installed TAGame.upk to its supported
original hash, and no active native-appearance journal remained. Only the
requested release/2.6.7/RocketSwap-2.6.7 folder is updated. Real-game launch
confirmation is still required; live appearance must not be re-enabled based
solely on the earlier mocked VM tests or package roundtrips. Candidate v2 notes
below are superseded by this recovery section.

## Typed live-preview v2 — current candidate

Only release/2.6.7/RocketSwap-2.6.7 is retained as a release directory. The
extra RocketSwap-2.6.7-live-look copy was removed at the user's request.

The appearance bridge is reimplemented with ABI RocketSwap.Look.v2. The menu's
WorldInfo obtains a local PlayerController. Its Player is dynamically cast to
Engine.LocalPlayer, checked for null, and only then passed to the preview
getter. The getter's actual serialized parameter class is verified during
package generation; an incompatible contract stops preparation. OnlinePlayer
is no longer used as a substitute. A regression fixture injects that wrong
runtime type and confirms the preview getter is never called.

The reader first requests a read-only scope/component/asset probe. Material
and wheel-control writes occur only when settings or preview identity changed.
All-off startup sends zero preview calls. A GameInfo_GFxMenu_TA guard precedes
controller/player/preview lookups: matches, Free Play and other gameplay worlds
defer both probes and writes. Returning to the menu applies the latest pending
settings once. There are no new frame hooks, actor searches or polling timers;
the existing five-second connection is reused.

Headlights and solid trim update material instances on the local preview only.
An Outer ownership check prevents writing shared asset instances; an explicit
CreateAndSetMaterialInstanceConstant call obtains a component-owned copy when
needed. A second ownership check gates the parameter write. Tests start with
shared materials and verify the shared asset stays untouched, private copies
are created once, and subsequent edits reuse them. Material loops are bounded
at eight body slots and two slots on each of four wheels.
Camber updates only its four wheel-control rolls. Disabling a color override
uses the stock ResetMaterials/ApplyPaintSettings path synchronously, then
reapplies any remaining enabled override. This restores the launch appearance,
including launch-time customization, rather than rewriting gameplay assets.
Ordinary color/angle edits do not rebuild the car or replay unchanged writes.
Rainbow trim still uses launch-time preparation and is labelled accordingly.

Typed generated-script execution, malformed player-contract rejection, wrong
runtime player type, match deferral, disabled-startup zero calls, read-only
probe behavior and write deduplication are checked. Source AS3 reader methods
are also exercised. Encrypted native/UI package roundtrips and isolated helper
recovery are required packaging checks. These tests do not establish actual
shader rendering, engine stability or FPS performance; real-game acceptance of
v2 remains necessary. Earlier rollback and experiment sections below are history.

## Crash rollback — current behavior

The user's real game crashed after the live preview appearance feature was
enabled and then crashed again during startup even with headlights disabled.
The log reports: Failed to find function GetUniqueNetId in OnlinePlayer_TA.
The generated appearance path passed OnlineGame.GetPrimaryPlayer (OnlinePlayer)
to CarPreviewSet.GetPlayerCarPreviewActor, whose serialized parameter type is
Engine.LocalPlayer. Mocked native tests did not validate that engine type
contract and therefore did not detect the fatal mismatch. A saved appearance
file armed the command even when every feature was off, explaining the startup
crash loop.

Live appearance is now disabled at all three boundaries: no settings payload
from the server, no AS3 dispatch, and no generated native appearance command.
The unsafe generator and its misleading execution fixture were retired.
Regression tests cover saved enabled/disabled configurations and absence of the
command in source, compiled ABC and generated native script. Existing lobby
switching stays enabled; headlights, wheel trim and camber use launch-time
preparation again. The experimental appearance sections below are superseded.

Original game package hashes and absence of active appearance recovery journals
were checked after the crash. The rebuilt helper was tested on isolated copies
for preparation, cached relaunch and exact recovery. Both local release folders
receive the rollback. Real user launch confirmation remains pending.

## Snow backgrounds and live preview appearance

The selector now offers 17 backgrounds, adding Utopia Coliseum (Snow) and Park
(Snow). Their installed BG packages are registered with WorldInfo.StreamingLevels
using verified empty export slots. Both are included in the old-level unload
list, and both selector branches are connected. The remaining 15 enum entries
are not offered because matching usable BG packages/loading setups have not
been recovered from this installation. Full gameplay maps are not loaded as
substitutes.

The existing game-owned response also carries bounded appearance settings.
The UI sends them through the same reserved shell command path at the existing
five-second polling interval. There is no additional timer, per-frame hook,
actor scan or file write inside the game. The command obtains the primary
online player's preview actor from the menu's preview set. Gameplay worlds
return deferred before material or bone changes.

Solid headlight colors use HeadlightColor on conditional material instances.
Solid wheel colors use the existing RimColor/CustomColor/PaintColor channels.
Material loops are bounded at eight body slots and four slots on each of four
wheels; unsupported shader channels naturally have no visual effect. Existing
instances are reused. Camber changes only roll on four per-preview wheel
controls, preserving pitch/yaw, suspension and physics. Color/angle updates do
not request loadout rebuilds. A changed enabled/disabled mode requests the
preview's native RefreshLoadout; restoration behavior must be checked visually
on each supported body, particularly when a launch-time material curve exists.

Rainbow trim continues to use its launch-time authored curve and is explicitly
labelled as requiring a relaunch. Gameplay appearance preparation is unchanged.
Headlight material support remains body-dependent. This is not a claim of live
updates to match cars or every rainbow setting.

Mocked execution of the generated script checks material targets, all four
wheel signs, settings bounds, match deferral and refresh suppression. AS3 method
tests check the combined response parser and command arguments. Native/UI
encrypted roundtrips, the 17-choice graph/dependency check and isolated frozen
helper recovery are part of validation. Actual rendering, toggle restoration,
frame times and memory behavior still require in-game acceptance.

## Expanded menu and transitions

The updated build offers 15 arenas. Added Forbidden Temple (Night), Fire and
Ice, Oasis, Vida and Tokyo Hax. Night uses its existing scene and repaired
streaming link. Four older backgrounds use the stock neutral menu camera and
postprocessing path with their installed BG/SFX levels. Original active graph
objects are retained. New actions occupy verified empty, unreferenced export
records and are registered with the existing main sequence. The original
unload-all path and complete dependency lists prevent accumulating arenas.

Menu preparation now belongs to the existing native appearance recovery journal
alongside TAGame. Both packages restored to their exact initial hashes in the
isolated frozen-helper test. The installed game was not modified by validation.

The transition uses a 0.3-second fade out and 0.4-second fade in, with the stock
Finished links controlling fade-in after loading. Relevant lobby streaming
actions now use nonblocking loads. This is a native fade transition, not a new
loading-screen movie or spinner. Streaming properties and the complete property
streams were verified after encrypted roundtrip. Visual smoothness, camera
framing on the restored backgrounds and actual frame times require in-game
acceptance.

The graph verifier accepts --prepared-menu for inspecting the prepared copy.
It verified all 15 selectable IDs against scene links, streaming actions,
registered sublevels and installed dependency files. Native generated command
tests and actual AS3 reader-method tests also pass. C++ application and managed
proxy compilation succeeded. The rebuilt native helper, proxy assembly and app
were copied together to the local release folder. No remote release was made.

The lobby selector now saves an explicit live choice alongside the launch
configuration. Default requests survive removal of an otherwise empty catalog
configuration. Saving creates the Profiles directory and publishes atomically.

The default build reuses the existing game-owned UI connection. Its response
carries the choice; no additional network listener, timer, frame hook, memory
scan, injected DLL or BakkesMod component was added. The existing reader checks
at five-second intervals, so application is asynchronous.

Preparation adds a guarded command to GFxShell_TA.ReplaceHtmlEntities. Ordinary
strings retain the original function body. Exact allowed arena commands obtain
the UIConfig singleton and emit its native MainMenuBG change delegate, which
drives the stock menu scene and streaming graph. A GameInfo_GFxMenu_TA guard
defers commands during gameplay. Native equality checks and reader-side
deduplication prevent repeated streaming for the same selection. Preparation
shares the existing underglow recovery owner and versioned preparation cache.

One launch through the updated app is needed to load the bridge. Subsequent
choices can be requested while the game stays open. The ten currently wired
arenas and default are supported; disconnected menu entries remain excluded.
The shared reader is enabled in the normal ROCKETSWAP_DEVELOPER_TITLES=ON build.

Validation completed:

- Native C++ application build and existing post-build binary/reward checks.
- AS3 compilation and encrypted GFxShell_SF/Startup package roundtrips.
- Final encrypted TAGame roundtrip; only the intended shell function changes.
- Generated-script execution against mocked native functions: all choices,
  default, missing singleton, unknown commands, ordinary text, branch addresses,
  gameplay deferral and repeated commands without extra delegate broadcasts.
- Actual AS3 reader-method tests: native call arguments, retry/deduplication,
  default restoration and preservation of title roster handling.
- Existing bridge, appearance-cache and Instant Suite regressions.
- Frozen helper preparation on an isolated TAGame copy with lighting/camber off,
  a cached second preparation, and exact original SHA-256 restoration both times.
- Installed Rocket League files stayed unchanged throughout these checks.

In-game visual switching, graphics loading stalls and CPU/GPU frame times have
not been measured. Mocked VM execution and package roundtrips do not prove the
behavior of the real UnrealScript/Scaleform runtime. No zero-impact FPS claim
is made. The game can incur its normal one-time arena loading cost when switched.

Updated local app: release/2.6.7/RocketSwap-2.6.7/RocketSwap.exe, with the matching
rebuilt native-avatar helper. No installer, remote release or repair archive was
published.
