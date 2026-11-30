# Custom-car rendering and UI update

- Removed the title-bar author credit.
- Matched Pictures selection accents, slider styling, UI palette and typography. Forced recompilation because copied files retained older timestamps.
- Custom cars now receive their mesh-authored material slots after stock paint updates, using SetMaterial to notify the renderer.
- Honored the pack's HideWheels setting for the four-wheel layout after wheel creation and paint refresh.
- Cleanup is scoped to the local player's successfully loaded custom mesh. Opponents and failed model loads retain stock visuals and physics.

Validation: nine loader/visual VM tests passed, including instruction boundaries, imports, stock/remote isolation and material/wheel behavior. The frozen helper prepared the actual imported PattyMobile pack on disposable game copies and restored original bytes exactly. Native x64 build, packaged runtime and season-reward smoke checks passed. Repair archive verified against all 4,460 packaged runtime files. Release executable and version manifests match the rebuilt executable.

Release: release/2.6.0/RocketSwap-2.6.0/RocketSwap.exe
Backups: build/custom-car-render-fix-backup

Actual in-game appearance still requires visual confirmation. Package checks do not prove that the rendered model now matches the supplied reference screenshot. Nothing was published.
