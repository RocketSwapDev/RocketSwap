# Local-player wheel camber - October 22, 2026

The static implementation tilted all players using a prepared body. The first
local-only replacement failed live: native AnimTree rebuilding assigns control
names such as SkelControlSingleBone_17 and sets ObjectArchetype to
Engine.Default__SkelControlSingleBone. Neither the exported name nor its
archetype identifies the original prepared control. The game log demonstrated
this in both the menu preview and Freeplay. Earlier offline tests did not model
this native copy behavior.

The replacement marks the copied BoneRotation property itself. Pitch and yaw
contain 17 and 29 complete turns (65536 Unreal rotation units each); both have
zero angular effect. Roll defaults to zero. Only the four suspension-parent
controls receive these values and rotation-enable flags. Object names,
ControlName, imports, class layouts, steering, wheel spin and physics are kept.
The marker is retained when setting or clearing an instance's roll. Other
bodies are never written. The body-cache revision excludes all older outputs.

CarMeshComponent_TA.InitWheelControls applies the angle after native setup.
Car_TA.OnControllerChanged handles possession changes. A separate
CarPreviewActor_TA.PostInitAnimTree callback covers preview animation setup.
Gameplay cars require a local player controller; remote players and bots keep
zero roll. Prepared controls are reset before testing ownership, so losing
ownership also clears the angle. The angle is added to suspension parents in
component space, before the stock steering and spin controls.

Validation: eight generated VM execution tests include renamed copies with
generic archetypes, preview setup, local/remote copies of the same body, late
possession, losing ownership, missing controls, foreign bodies and full-turn
marker retention. Three cache tests pass. The actual Octane package passes
encrypted roundtrip verification with original object names and unchanged
suspension/spin properties. The final frozen helper passes cold/warm selected
body preparation, exact callback matching, unchanged imports/unrelated exports,
and exact restoration. Release helper hashes are recorded in
wheel-camber-local.json and the release package manifest.

Live acceptance of this replacement is still pending. Callback/reset/applied
messages remain in the game log so package-test success is not confused with
actual in-game application.


## Startup regression and correction

The v4 launch did recognize the copied marker and logged both reset and local
application. It then crashed. The dump shows an array pointer containing the
pitch marker's bytes (0x0011000000000000). The generated Let statement was
inside Context(control,...). Unreal execLet evaluates its lvalue with
Stack.Object, so an unqualified InstanceVariable there addressed the callback
mesh/car instead of the wheel control. Package roundtrips cannot detect this.

The correction emits Let(Context(control, BoneRotation), rotation), matching
stock TAGame assignments. The VM fixture now models Stack.Object when resolving
a Let lvalue and explicitly rejects the old nested assignment. Nine VM tests
and three cache tests pass. The game files were verified restored byte for byte
and camber was switched off during recovery. The corrected helper still needs
a live launch check; no visual acceptance is claimed from offline tests.
