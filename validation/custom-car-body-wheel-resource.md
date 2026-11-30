# Custom-car wheel resource removal and pack base-body support

The HideWheels branch now clears the StaticMesh resource with SetStaticMesh(None, false), as well as hiding/scaling the visual wheel component. This avoids relying only on render visibility. No physics wheel, collision or handling objects are removed.

Reference behavior inspected: https://github.com/smallest-cock/CustomCar/blob/master/src/components/CustomCars.cpp (hideWheels). The implementation here encodes the matching Engine function calls into the existing file-based helper; no BakkesMod/plugin dependency was added.

The importer no longer hardcodes Octane/BodyID 23. Valid positive pack BodyIDs are preserved through catalog loading, native UI and the runtime's local-body guard. The UI identifies the required base car. The failed Koenigsegg archive declares BodyID 403; it has been imported into the user's existing model library, preserving the current selected model.

Checks passed:
- 10 generated-loader/visual tests, including BodyID 403 vs 23, remote isolation, failed-load fallback, wheel resource removal and original instruction preservation.
- Actual PattyMobile (23) and Koenigsegg (403) archives imported and prepared by the frozen helper on disposable game copies; original TAGame bytes restored exactly.
- Native x64 build, runtime binary validation and packaged reward tests.
- Final repair archive matches all 4,460 packaged runtime files.

Release: release/2.6.0/RocketSwap-2.6.0/RocketSwap.exe
Backups: build/pack-body-wheel-fix-backup

No live in-game render was inspected for this revision. In-game confirmation of the circled pieces and Koenigsegg rendering is still required. Nothing was published.
