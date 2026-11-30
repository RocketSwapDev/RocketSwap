# Local test release — October 21, 2026

The complete application is ready at
`release/2.5.0/RocketSwap-2.5.0/RocketSwap.exe` with its adjacent `assets/`, both
launchers, update bootstrap and updater. This is a public-channel 2.5.0 compile
for local testing; no package was uploaded or published.

Includes the offline inventory reward/reveal fix and the updated menu revision
compatibility fix, including exact menu cleanup and portrait compatibility.
It also includes the reproduced repeated-cleanup fix, skipped unused color
helper, corrected installation-folder selection/encoding, and specific messages
for the supplied RS-E01 causes. See validation/launch-errors-rs-e01.md for the
remaining Application Control, incompatible-pack and remote missing-file cases.

Native Release compilation, overlay/launch/menu contracts, packaged runtime and
season-reward checks, all three menu/preset bridge revisions, scoreboard artwork,
protected inventory/title contracts, rank serialization, and the final release's
frozen inventory preparation/cleanup/offline registration checks passed. The
matching repair archive verifies all 4,476 helper files against the packaged
runtime. All 15,487 release files are independent, with no source hard links,
directory links or source/debug artifacts (apart from the intentional frozen
custom-texture Python runtime files). Windows file/product versions are 2.5.0;
there is no private-build restriction or private-build metadata in the folder.

EXE SHA-256: `e73c31d9ac46d473a5be9a613a32501123521b1cd6565914cb017818267f1d7d`

Evidence: `build/menu-appearance-fix/local-release.log`,
`build/menu-appearance-fix/release-folder-verification.json`, and
`release/2.5.0/portable-manifest-2.5.0.json`.
The latest recovery/error/folder checks and refreshed repair archive are recorded
under `build/launch-recovery-fix/`.
The release also includes the saved underglow brightness slider and rebuilt
appearance helper. Current brightness/settings/cache/package/recovery evidence
is under `build/underglow-brightness-fix/`; see validation/underglow-brightness.md.
The slider now extends to 200%, preserving 100% as the original intensity. The
latest rebuilt release and validation evidence are under
`build/underglow-brightness-200/`.

After additional disk space became available, the temporary low-space file links
were replaced with hash-verified independent copies. The release build script
now uses normal CMake installation/copying. No game was launched by validation;
the offline popup and menu appearance still require the user's live test.
