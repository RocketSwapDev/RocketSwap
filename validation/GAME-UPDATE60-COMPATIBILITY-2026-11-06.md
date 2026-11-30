# Rocket League Update60.1 compatibility — November 6, 2026

Implemented in the `RS-V2.6.1` working copy. The original `storm new pfp`
workspace and installed game under `D:/EG/rocketleague` were not modified.

## Confirmed cause

All 21,124 installed files (44,267,336,990 bytes) matched the newer local Epic
manifest for `++Prime+Update60.1-CL-533021`. The affected user's menu hash is
identical to this verified installation. The inventory preparation helper still
required an earlier `ProjectX.upk`; the menu patcher did not recognize the new
`GFxShell_SF.upk`. A previous frozen helper reproduced the user's exact
`Update RocketSwap for this game build before spawning items.` failure on copies
of these verified files, without changing them.

Inputs were copied into `build/game-update-20261106/inputs` and SHA-256 checked
against the complete Epic-manifest verification receipt before any patch work.
Source-file backups are under `build/game-update-20261106/before`.

| Verified source | SHA-256 |
| --- | --- |
| ProjectX.upk | `9f91e50889c3a069cb01fff3d3a537887c9272e29047cbac09cff11798238c24` |
| GFxShell_SF.upk | `936ffb471c126bcb678836d7a76136d0b6041a8eecd6376371b70d008f839382` |
| Startup.upk | `343efb7f02734cd9b693d56cb8e967b9618c4ad3dc3314de4a8cdc0d8c7f187b` |
| Engine.upk | `6430c58670a9b0b14d9778fc3c5d631dd5fe85cf5957ff031a64b0f2d237f107` |
| TAGame.upk | `599bbd96ae751d7700484c287a94906b090ecd4c1e4c77493e5c9628cce34215` |

The start-menu, play-menu and garage packages used by the existing patches remain
on their previously supported revisions. The executable's version resource is
still `1, 0, 10897, 0`, so that resource alone cannot distinguish these packages.

## Implementation

- Inventory preparation accepts the exact verified new source alongside the
  earlier supported source. All four pinned inventory function hashes, both
  pinned title-bridge function hashes, reserved empty export slots, class maps
  and scalar-field checks still pass unchanged. Full rebuilt-package roundtrips
  pass for inventory alone and inventory with the title transport.
- The new menu patch is built from this revision's own source. Only its three
  supported movie allocations are changed, retaining the existing preset bridge
  and exact package loader layout. The resulting packaged asset is
  `assets/tools/menu-ticker/GFxShell_SF.update60.upk`, SHA-256
  `34585783ac498de6ac6553d5fe2084959587d5b1d197e67fc5de0781a8647efa`.
- Native revision selection and the managed menu watchdog map this new patch to
  its own verified original backup. Earlier supported menu revisions remain.
- Profile-picture/shared-title/Instant Suite preparation recognizes the verified
  new shell and startup sources, including a shell already carrying the new menu
  patch. Recovery journals retain the actual original revision.
- Ping and underglow/camber retain their existing guarded patch algorithms, with
  the additional verified Engine/TAGame sources accepted. Their existing layout
  checks and full package roundtrips pass on these source copies. Source hashes
  remain part of preparation cache identities.
- Unknown/corrupt sources, unavailable backups, active-game guards, concurrent
  file changes and recovery ownership checks remain enforced. No generic hash
  bypass or fallback to an older game's package is introduced.

## Verification

- Source integration and the rebuilt frozen helper prepare and restore copied
  packages for inventory, combined inventory/title transport, the full menu +
  portrait + shared-title + Instant Suite chain, ping and underglow.
- Frozen integration also covers the common shared-title viewer with portraits
  and Instant Suite disabled. Repeated combined preparation hits all four UI
  caches and still restores the exact new original files.
- A corrupt copy of ProjectX remains rejected without changing it or publishing
  an applied recovery session. All copied source fixtures remain unchanged.
- All 22 existing avatar/texture/recovery, ping, developer-bridge VM and Instant
  Suite settings tests pass using these new decrypted package fixtures. The VM
  tests retain normal clipboard behavior and reserved-call behavior.
- The native menu-revision and launch/rollback contracts pass. Managed recovery
  restores the actual new patched menu to the exact new stock file, including
  repeat cleanup. Its existing bad-backup, active-game and concurrent-change
  checks also pass.
- All four packaged menu revisions pass banner/preset-bridge validation. Native
  Release and the self-contained title helper build successfully; the native
  avatar helper is rebuilt with the existing unchanged ABC modules.
- Both new repair archives are regenerated and checked against 4,460 helper
  files. Packaged runtime and menu validation are run on the staged build.
- A final SHA-256 scan confirms all 21,124 installed game files still match the
  pre-work verified installation. See `build/game-update-20261106/installed-game-after.json`.

Detailed source/frozen receipts, layout checks and build logs are under
`build/game-update-20261106`.

## Test build and acceptance

`release/2.6.1/RocketSwap-2.6.1-update60-test/RocketSwap.exe`

This is a separate complete test folder because Windows held the previous test
executable/title runtime open. Partial staging changes to the previous folder
were reverted; every file in that previous 15,519-file folder was verified
against its existing manifest before creating the new folder. Previous runtimes
are retained under `build/game-update-20261106/runtime-before`.

Close other RocketSwap copies before launching the new test build. No game was
launched or installed file patched during this work. The binary, recovery and
copied-file tests pass; actual in-game item delivery, menu appearance and
affected-user acceptance still need a live retest. No release/server publication
or Git commit/push is performed.
