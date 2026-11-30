# Octane target and cleanup-loader correction

Owner screenshots showed the prior wheel fixes did not resolve the visible pieces. Launch.log and the recent backup log show DynamicLoadObject successfully applies the custom skeletal mesh while LoadSeekFreeObject cannot find the corresponding _SF package. The visual-cleanup gate previously used only LoadSeekFreeObject, so it could skip cleanup despite successful model loading.

The visual gate now uses the same DynamicLoadObject path that the live log shows succeeding. Added RSCarVisual messages after the guard and each removed wheel resource to make live execution distinguishable from package-only tests. Replaced the exact-four wheel-array precondition with a length-checked, bounded traversal (up to 32 visual components). No changes to vehicle collision or handling.

Every imported pack now targets Octane, ID 23. Its authored BodyID is retained separately as sourceBodyId. Updated UI instructions and regenerated the existing catalog; retained the user's selected model. Koenigsegg no longer requires the user to equip BodyID 403.

Validation:
- 11 VM regression tests passed, including missing seek-free lookup with successful dynamic lookup, empty/partial/extra wheel arrays, remote and failed-load isolation, and Koenigsegg loading on ID 23 rather than 403.
- Frozen helper imported PattyMobile and Koenigsegg and prepared both for Body ID 23 on disposable game copies. Exact recovery passed for each.
- Native x64 build, packaged runtime validation and reward smoke tests passed.
- Repair archive verified against all 4,460 packaged runtime files.

Live UI inspection was attempted, but RocketSwap runs at higher Windows integrity than the automation helper. Final in-game rendering has not been verified. Do not describe the screenshot issue as visually confirmed fixed based on these tests alone. New RSCarVisual entries in the next game log can confirm whether cleanup executes.

Release: release/2.6.0/RocketSwap-2.6.0/RocketSwap.exe
Backups: build/octane-cleanup-loader-backup
Nothing was published.
