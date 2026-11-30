# RocketSwap developer handoff — RocketSwap 5.0 workspace

## October 12: current handoff

Start with HANDOFF_README.md for the current single build, recent preset/clipboard
changes and final-test status. Sections below are chronological historical notes;
their old folder names and intermediate test status do not override the current
handoff or release manifest. Current validation evidence is in cleanup-backups.

## September 23: tracker default and Items / Car Colors UI

- Tracker starts disabled unless the user explicitly enables it. The new
  tracker-enabled.flag records opt-in; the existing disabled flag takes precedence.
  The default-off runtime still supports the independent avatar overlay.
- Items supports Ctrl-click selection in grid and list views across filters and
  pages. Normal click returns to the single-item action flow. Spawn selected sends
  only the selected products, unpainted, through the existing batch delivery path.
  Successful batches clear selection; failed batches retain it for retry.
- Spawn All now uses the standard secondary button treatment on both item pages.
- Car Colors now uses a row navigator, a single large preview, a 5-by-3 swatch
  editor, and an inline color wheel with exact hex input. The base gradient
  endpoints and blend controls remain available. Palette persistence and runtime
  patch functions are unchanged. Visual and in-game acceptance still require
  manual review.
- Regression programs: tools/items-tracker-test.cpp (selection and opt-in),
  tools/catalog-paintability-test.cpp (paint metadata); existing live-spawn-tests
  covers delivery, duplicates, paint attributes, batching and retry behavior.

## September 23: current status and release checks

This section supersedes the historical investigation notes below. The folder
name is RS 3.0; the release version is still controlled by CMakeLists.txt.

- The production feature build now rebuilds the frozen season-reward helper,
  including its complete dependency folder. Previously it rebuilt only the
  managed rank bridge and could ship a stale reward helper.
- `verify-runtime.ps1` now executes the packaged reward helper against a copy
  of the shipped menu shell, from an unrelated temporary working directory.
  Level 0, level 8 and wins 10 passed. The source package remained unchanged.
  Native build/staging passed these tests too. No developer Python is used by
  the frozen helper. This is not a clean Windows VM or in-game rendering test.
- Reward recovery JSON contract test passed. Keep the rank bridge exemption in
  `protect-managed.ps1`: older obfuscation broke its recovery serialization.
- PFP is the native local overlay, not avatar-border package editing. It runs
  independently of tracking collection. Picture selection now commits settings
  atomically before deleting the previous image. Missing images report RS-P02;
  failed match-tracking setup reports RS-P03. Decoder errors report RS-P01.
- PFP capture tests could not run: `diagnostics/pfp` reference images and the
  detector test executable are absent. Do not claim public PFP rendering verified.
- The ticker was rebuilt against stock shell SHA256
  `7586ff859040eb3e9008351a825bc72381fd07f8a79cc68370c59b68c7684118`.
  Unknown game revisions remain rejected. Ticker appearance awaits live QA.
- Spawn rules were reverted to the RS OLD replacement policy; configuration and
  delivery tests pass, but public/ranked goal-respawn behavior awaits live QA.
- Car-color changes confirmed working by the owner were preserved. Custom decal
  experiments below are historical and must not be advertised as verified.

### Before distributing

Use `tools/build-production.ps1` with the version in CMakeLists.txt, not an old
ZIP from `release`. Send the complete generated portable folder/ZIP, not just
RocketSwap.exe. Do not package developer LocalAppData, avatar settings or game
backups. The production pipeline validates the final protected staging output.
On a second Windows account/PC test PFP import, restart, menu, scoreboard and
goal replay; test reward Original/0/8 and restoration; test two public-match
goals with spawned items. No update was published during this work.

The clean developer ZIP excludes build outputs, old releases/installers,
dependency caches and the duplicate repair archive. Its source and runtime
assets are retained; the production build regenerates the repair archive.

## September 21: public-build feature repairs

- Season reward failure reproduced against the protected 2.2.0 payload: its
  private Snapshot record loses constructor parameter names, breaking
  System.Text.Json. Preserve rank and texture serialization contracts during
  protection. Production now rebuilds feature helpers and checks the reward
  contract on the final staging output.
- PFP rendering stays active when Tracker collection is disabled. Disabled
  tracking does not save snapshots or count completed matches. Image import
  validates the Windows decoder and renderer failures produce RS-P01.
- Custom decals: the previous shared BlankSkin implementation FAILED visual QA:
  it bled into Interstellar and interpreted a Shinjuku channel mask as RGB.
  That route is disabled. Fennec/Shinjuku (4284/8913) now uses an isolated
  material namespace and compact private texture caches, retaining the original
  compiled Shinjuku shader and all mask channels. Only the default mesh material
  reference is redirected; stock material exports/caches are not patched.
  Other pack formats are rejected until an isolated route is implemented.
  Source and packaged-helper tests verify isolation and exact restoration on
  disposable fixtures. This is NOT proof of game loading/rendering: verify None,
  Interstellar, original Shinjuku, both teams, and a match before distribution.
  Follow-up live QA found a blank default body. Launch.log reported CreateImport
  failed for skin_grain_rs00_A_SF.skin_grain_rs00_A.MIC_Grain_Mono_A.
  The container name was incorrectly added as an outer package. The import now
  targets the actual exported skin_grain_rs00_A.MIC_Grain_Mono_A, with a matching
  skin_grain_rs00_A.upk filename for direct lookup. Regression tests compare
  the reference to actual exports, not a separately hardcoded invalid path.
  Restore supports both previous and corrected private filenames. Live rendering
  of this correction FAILED on September 22: None remains untextured while
  owned decals render correctly. Launch.log no longer reports the nested-outer
  error, but reports Accessed None 'SkinMaterial' and 'DefaultSkinMaterial' in
  ProductAttribute_Painted_TA. The external private-package route is NOT a
  validated fix; do not distribute it as working. Closing the app restored
  the installed mesh material references to (2, 158, 157), with the original
  body_grain.MIC_Body_Grain default material. Further work must establish actual
  runtime material loading, not merely serialized import/export name equality.
  Next candidate: explicitly preload the private material through the game's
  Engine.StartupPackages/Package setting (these keys are present in the installed
  executable). Apply appends a marked entry to Documents TAEngine.ini; Restore
  removes only that exact entry, retaining other settings and UTF-16 encoding.
  This tests the missing-preload hypothesis; it is not a confirmed rendering fix.
  That preload candidate also FAILED live QA. The latest implementation instead
  embeds the private cooked material graph into unused slots in body_grain_SF.
  It reserves existing FName references, keeps name/import/export table sizes
  and all original serial offsets fixed, remaps tagged properties, both cooked
  material resource texture arrays, and MIC static-switch FNames. Unknown layouts
  are rejected. The mesh's None material is now a positive local export index.
  No external private UPK or startup INI edit is installed. Old restore records
  remain supported. Tests compare all original nonempty export bytes and parsed
  property references and exercise packaged apply/restore. Live rendering of this
  embedded implementation still needs confirmation; do not call it release-ready.
  September 22 follow-up: user saw the normal None finish after applying. The
  UI automatically restored decal files on both app exit and app startup via
  RestoreSessionTextures, so closing RS before starting Rocket League erased
  the decal. Decals now remain applied across RS exit/restart until the user
  selects Restore; ball and boost-meter cleanup remains session scoped. The
  native Release executable was rebuilt and copied to the root RS 3.0 folder.
  The game result with a persistent embedded decal still requires live QA.
- Checks: reward unit tests (all levels/wins), release-contract-tests,
  custom-texture-runtime/test_port_safety.py, test_no_decal_material.py,
  runtime binary validation, native Release build, repair archive hash check.
- PFP placement and full decal appearance have not been tested in a live game
  in this session. Test with a new game launch before public distribution.
- Run the root RocketSwap.exe with the adjacent assets. Build outputs remain
  under build; no second installed application folder was created.

## Current source and build

This `RS 3.0` directory contains the current RocketSwap 2.0 source and
development executable for the RocketSwap-Share repository. The directory name
does not change the app version; use the source version and release script when
publishing an update.

- `RocketSwap.exe`: current development app. Keep the adjacent `assets` folder.
- `src`, `tools`, `third_party`, CMake files: application and helper sources.
- `NEW INSTALLER`: current installer executable and source.
- `installer`: release-packaging scripts, not a duplicate app.
- `.config`: build configuration (pinned .NET tools).

Generated application builds, helper bin/obj caches, test logs and backups are
not included. One movie fixture needed by reward tests is included under
`tools/menu-ticker-runtime/work/current-2026-09`.
Build fresh using CMake presets or `tools/build-production.ps1`.

## Changes in this handoff

- Tracker live-score panel: removed the square gradient that spilled outside
  the rounded border.
- Advertisement: blue RocketSwap Discord message, vertical separator, purple
  discord.gg/rocketswap, linked to https://discord.gg/rocketswap. Uses valid
  clickable HTML instead of the old malformed Link tags. The existing movie's
  other methods and package metadata are preserved. Live rendering needs QA.

- Season Rewards: separate displayed wins selector (Original or 0–10), saved as
  sixth rank-spoof.tsv field. Old settings remain supported. Restoring season
  rewards resets both level and displayed wins; rank restoration preserves them.
- Reward helper patches only the local SeasonReward Wins/Level display getters;
  actual account wins and earned rewards are not modified.
- Profile-picture instructions: Borderless in Video settings; match interface
  scales. Recording and runtime use the same controller-input decoder.
- Controller decoder tests cover Xbox buttons/triggers, 32 native joystick
  buttons, diagonal D-pad and release. Physical hardware/driver validation is
  still required, particularly PlayStation devices and Steam Input mappings.
- Arena colors confirmed working by the user. Keep the package/proxy approach.
- Arena preparation uses a bottom-right progress toast. Proxy reload errors
  keep working settings; cleanup refuses while Rocket League is running.

## Release checks

Packaging regression corrected: RankSpoofBridge and TitleProxyHost must be
published with `-r win-x64 --self-contained true`. A framework-dependent
runtimeconfig copied over bundled host files makes those helpers fail even
after Repair. Runtime validation now rejects that configuration. Test the
native title host with tools/title-runtime-load-test.cpp, which loads bridge
entry points without starting a proxy or modifying certificates.

Arena Restore now saves independently from proxy startup, resets picker
previews, and refuses to claim verified defaults if its original backup is
missing. The user's installed package was inspected and matched original
normal/colorblind palettes, lookups and default team colors during diagnosis.

This is a development build, not a newly protected production release. Use
`tools/build-production.ps1` for the protected release and matching repair
archive. Do not publish old files already in release or _Archive as this update.
Before publishing, check wins 0/10/Original in-game, season-only Restore, physical
controller bindings, and certificate cleanup after a complete game exit.
Automated tests do not guarantee every user's setup is error-free.

## Custom No Decal status (2026-09-22)

- Fennec Shinjuku pack `6af6e7c7-a0f5-47c3-8c41-2e90740476b1 (2)`
  contains a shader mask, not finished RGB artwork. Patching shared body
  textures changes owned decals; merely converting the mask does not reproduce
  the intended appearance.
- The private-material attempt embedded the donor shader graph into
  `body_grain_SF.upk`. Offline package checks passed, but three live launches
  crashed during startup; the latest 16:46 crash was a RocketLeague.exe
  access violation `0xc0000005`. Do not publish or reactivate that code based
  on offline tests alone.
- The original game `body_grain_SF.upk` was restored and hash-verified
  (`6F4FF867AEECDC1623D2C799ADA7DCFC221816298DFF229ED4542A6EB24BB5F4`).
  No private RSDecal texture cache remains installed.
- No Decal apply is now disabled in both the managed bridge and direct helper.
  The desktop UI ignores an old `active-pack.txt` label unless an actual active
  patch record/backup exists. The stale marker and vanilla recovery backup were
  left in place; do not mistake either for a live patched game.
- A working standalone No Decal implementation has **not** been achieved.
  Any future design must preserve named decals, use the original Shinjuku
  shader correctly, survive actual game launch/garage/goal testing, and only
  then be re-enabled. Do not claim this feature is fixed in the public build.

## September 22 follow-up: private texture experiment

- A new `private_no_decal_texture.py` clones only Fennec's stock BlankSkin
  Texture2D into a private export/cache and redirects only the default
  `MIC_Body_Grain` Skin property plus both cooked resource references. This
  launched successfully and showed the Cloud9 shapes on No Decal without the
  prior startup crash. The user's screenshot showed white body/dark clouds,
  not the black/pink online reference. Named-decal visual QA remains pending.
- A temporary import of the game's *stock* Shinjuku MIC into the No Decal mesh
  rendered untextured. It was restored; that external-material route is ruled
  out for this build. The private texture candidate was restored afterward.
- An experimental dark-mask conversion is currently installed for the user's
  next screenshot. It is backed by `fennec_none_material.json` and the vanilla
  Fennec package. Its appearance has NOT been verified. Do not ship or enable
  it in the app yet. The `RocketSwap.Textures.exe` Apply path remains disabled.
- `test_private_no_decal_texture.py` checks isolated export/cache references,
  exact restoration, and source-image preservation. These are offline checks,
  not a substitute for user visual testing.

Cleanup is recoverable: older duplicate app folders, test outputs and backup
folders are in the sibling `Development Recovery` directory, outside the
developer handoff. No source or backup data was deleted.

## October 2: lobby background and MP3 removal
- Misc > Lobby connects the existing MainMenuBG catalog rewrite. All 16 offered IDs were confirmed in the installed TAGame package name table; installed BG map packages were checked. Config save starts/reloads the prepared proxy. A game restart through RocketSwap is required; live rendering is not yet verified.
- Catalog tests cover every offered ID, unknown-ID rejection, disabled passthrough, idempotence and unrelated data preservation.
- Remove MP3 restores an active bank replacement or disables crossbar event playback before clearing the selection and cached imported audio. The original uploaded MP3 is retained. Applied bank removal requires Rocket League closed. Native tests cover all three sound types using disposable banks.
- Removed the Custom Sounds status text including Ready. Native page previews checked Remove MP3 and the Lobby tab.
- Game menu font/color research found GFX_MainMenu_SF imports GFX_Fonts/gfxfontlib.swf and uses $NormalFont, $HeaderFont, $HeaderThinFont, plus compiled TextFormat/ColorTransform logic. No verified configurable menu-wide font/color path was found, and no speculative control is shipped.
- Current package: release/2.3.2/RocketSwap-2.3.2-lobby-sound-removal. Full protected release build, binary checks, reward tests and 4291-file repair verification passed. Previous release archived to build.

## October 2: black lobby root cause and correction (supersedes 16-arena entry)
- User selected MMBG_TokyoHax and the lobby went black. Previous research established enum/package existence only; that was insufficient.
- Decrypted current MENU_Main_p and inspected BOTH SeqAct_MainMenuSwitch_TA OutputLinks arrays at the ROOT property stream (offset 4, not heuristic property scanning). The first connects scene/postprocess setup; the second connects native MultiLevelStreaming actions.
- Legacy choices through TokyoHax have empty switch outputs. WoodsNight has scene setup but no streaming output. Thus a BG file and an enum name can still produce a black lobby.
- Corrected offer/allowlist to 10 choices with both connections: EuroDusk, AquaGrass, BeachNightGrass, Woods, TokyoArcade, FutureUtopia, Anniversary, Mall, Paris, FuturaNight. FutureUtopia and Anniversary newly offered; disconnected legacy choices removed.
- Native setter rejects disconnected IDs; startup disables saved unsupported choices before saving/starting the proxy. Catalog proxy independently rejects them.
- tools/verify-lobby-backgrounds.py decrypts read-only game copies, extracts enum order and native switch links, validates every streamed map/audio/effect dependency exists, and compares native/proxy choices to actual graph support. Passed on MENU_Main_p SHA256 391894eb19637aaa2e134ee50ccbff58553ccb639472a1771b178ccd411c5493. Report in build/lobby-research/verified/report.json.
- Proxy tests passed all 10 choices plus rejection of 8 disconnected previously offered choices, unknown IDs, disabled passthrough, idempotence and unrelated-data preservation.
- User's persisted TokyoHax override reset to disabled/default; pre-change config copied to title-swaps.before-lobby-fix.json in the local settings folder. No installed game packages edited.
- Live visual testing has not occurred: game is closed. Restart through the corrected build and choose Neo Tokyo (Arcade) or another offered choice to verify.
- Corrected protected package completed: release/2.3.2/RocketSwap-2.3.2-lobby-loading-fix. Native/managed build, reward contracts and 4291-file repair archive verification passed. Previous release archived; one current release remains.

## October 3: extra lobby arena and Menu Text
- User confirmed a previously offered lobby works. Added Forbidden Temple (Night) as an opt-in testing arena; other disconnected legacy IDs remain rejected.
- New MenuCustomization helper reconnects ONLY the missing WoodsNight streaming output to the game's existing night loader. Existing scene setup and global unload already cover it. Package/export lengths and offsets are preserved; unused editor descriptions supply the required space.
- Misc > Menu Text offers Game default, Regular and Heading built-in fonts plus a neutral-label color picker. Changes MainMenu/UIShell DefineEditText and matching DoABC font aliases without changing movie sizes. Special fonts, colored warnings and existing RocketSwap ticker are retained; dynamically styled/highlighted labels may retain original styling. Arbitrary uploaded fonts are not supported.
- Both features require game closed to apply and restart. Helper checks process again before commit, pins supported game-package hashes, records exact original backups, validates ownership and refuses unknown modifications. Apply prepares every file first, journals known hashes and rolls back on failures. Restore uses exact originals.
- Native launch preserves owned styled shell packages. Extra arena is offered/re-written only while the installed repair hash matches; verifying game files disables the extra choice until re-enabled.
- Disposable-copy tests passed: only the missing switch link changes, other routes/export offsets preserved, all fonts/colors, deterministic reapply, ticker preservation, exact restore, foreign modifications rejected and game-reopen cancellation. Actual installed packages untouched. Proxy base/extra gating tests passed. Native UI screenshots reviewed for layout.
- Live in-game visual checks of the NEW night arena and text customization remain pending; offline checks cannot establish rendering.
- Protected release completed: release/2.3.2/RocketSwap-2.3.2-extra-lobby-menu-text. Frozen helper apply/restore passed for both modes on disposable packages; restored hashes match the actual installation. Native/managed builds, binary validation, reward contracts and 4366-file repair verification passed. Final native correction lets Restore original work even with a partially entered color; incremental build and reward smoke tests passed, release EXE/manifest updated. EXE SHA256 5f25c98941eceef23f11c9a7542c2de19b96a866c3ca75605755475b687f3794.
- Previous lobby-loading-fix release archived to build after validating absolute paths. One current release folder remains. Actual installed game packages unchanged.

## October 3: main menu style correction and page refresh
- User confirmed neutral labels changed, but Play/Item Shop/etc stayed white/gold. Decompiled installed menu movies using the upstream JPEXS command-line exporter. RootMenu uses tagame.controls.MenuButton; its runtime ColorTransform overrides DefineEditText colors.
- Custom color now replaces ONLY MenuButton.setTextColorTransform with the existing superclass setter receiving the chosen RGB transform. Same function code size, NOP padding, verified max stack; does not recolor shared Colors constants or every texture. Patched MainMenu, UIShell and compressed CodeLibrary copies because classes appear in all three domains. Decompiler read-back confirms super.setTextColorTransform(new ColorTransform(0,0,0,1,R,G,B,0)).
- Fonts now use actual embedded game families: Arial, Arial Narrow, Arial Narrow Bold, Bourgeois Medium and Bourgeois Thin. Confirmed names/glyph exports in installed Fonts_EFIGS. Rebuild DefineEditText font-class fields and ABC alias strings while retaining pool indexes and relative code branches.
- Font strings can change length. Rebuild RawData size and export size/offset tables, then use existing encrypted-container rebuilder. Round-trip verifies every export against the intended package. Unrelated exports, including EngagementIcon, remain exact; ticker content retained from backup baseline. Lobby patch strategy is unchanged for legacy restoration only.
- Removed Extra arena (testing) card/choice. Native and proxy reject WoodsNight even with Extra=true in old config. Only 10 arenas with existing scene+streaming links offered. Use game default can restore an already-installed extra graph patch (game closed); exact backups retained.
- Lobby now has current background card and arena grid. Menu Text has six visible font buttons including default, color controls with preview, Apply to game and Restore original. Launch platform availability is readable text beneath each launcher name: Launcher found / Launcher not found.
- Copy tests cover all five families, button patch presence, unchanged unrelated exports, deterministic reapply, exact restoration, foreign-file rejection and game-reopen cancellation. Tests use verified original backups when user's installed style is active, and verify actual installation remains untouched. Proxy tests reject removed choice even with legacy flag.
- Live visual testing of new button color/font patch remains pending. User must Apply to game again in new build and restart to replace their previously applied partial style.
- Protected release completed: release/2.3.2/RocketSwap-2.3.2-menu-style-fix. Native/managed build, binary headers, reward smoke/contracts and 4366-file repair verification passed. Frozen helper apply+restore succeeded for all five font choices; release helper hash matches tested helper. Native previews of Lobby/Menu Text/Launch reviewed with no overlap. Actual installed style/game files not modified during this work.
- Prior extra-lobby-menu-text release archived to build with verified absolute paths. One release folder remains. New EXE SHA256 db18e29ab7973b316578a93ee62265e0c9e48b997d5cdcdc9cc53dc34134be76.

## October 3: crash recovery and removal of Menu Text (supersedes previous styling entries)
- User reported startup crashes after applying the new menu style. Crash logs reached Engine initialization and an access violation at RocketLeague.exe RVA 0x2db7dd. Read only relevant logs; do not expose command-line authorization values in future diagnostics.
- Preserved faulty packages in build/menu-crash-investigation. Restored GFX_MainMenu_SF, GFxShell_SF and MENU_Main_p from validated exact backups. User explicitly confirmed Rocket League opens with originals.
- Investigation observed that the resized GFxShell moved 109 Texture2D exports after CodeLibrary/UIShell. Offline export-byte comparison had failed to ensure cooked file addresses stayed valid. The precise native dereference was not isolated. A fixed-slot candidate was prepared, but user cancelled font/color customization instead of confirming its visual behavior. Do NOT describe that candidate as live-tested or ship its UI.
- At user's instruction, removed Misc > Menu Text, its controls, config API and apply backend. Fonts/colors are reset locally to default and both original text packages are installed; MENU_Main_p is original as well. Existing ten-arena Lobby grid remains.
- Frozen menu helper now rejects all customization apply requests and only permits validated original-file restoration. Kept recovery/backups for users upgrading from the affected builds. Native launch checks the legacy active text journal and restores original packages before the ticker/launch; errors block launching rather than launching known modified files.
- Recovery copy test used the actual crash-causing packages and successfully restored both exact originals. Frozen helper rejected removed apply, preserved input files, and restored originals. Source scan has no Menu Text UI or ApplyMenuText/DrawMenuText/MenuTextConfig API.
- Final protected release completed: release/2.3.2/RocketSwap-2.3.2-original-menu-restored. Native/managed binaries, reward smoke/contracts and 4366-file repair validation passed. EXE SHA256 3a54270f7abb7db2bfb7e7493131cfb458612713a32a46828db8c262c4b05b39. Removed-feature helper verified frozen. Both prior styling/candidate releases archived with verified absolute paths; one current release remains.
## Custom decal and spawned-item fixes (2026-10-03)

- Current release: `release/2.3.2/RocketSwap-2.3.2-decal-inventory-fix`.
- Named decal textures now use tagged game metadata for pixel format, dimensions,
  cache offsets and every mip, including inline small mips. The old byte-size
  guesses could interpret compressed pixels as BGRA or omit the small textures.
  Unsupported auxiliary textures are excluded; unknown selected artwork fails
  validation. BC7 artwork is encoded as BC7. Invalid images cannot become blank
  textures. Decal RGB underneath zero alpha is preserved instead of composited
  away. Body-only full-color artwork uses opaque carrier alpha; named packs retain
  their original mask semantics/material. Paintability no longer excludes an
  otherwise compatible unpainted decal target.
- Custom decal redirects have a recovery record. Replacing a pack restores its
  previous target redirect, and page-wide Restore also resolves legacy pack
  targets. Unsafe No Decal material injection remains disabled. Existing game
  menu font/color removal and original-file recovery remain intact.
- Spawned items are registered with stable IDs and restored on each RocketSwap
  game connection, including cached-inventory launches with no full inventory
  RPC. Offline item/title spawning queues records without editing the game save.
  The save bridge and managed relay share a named mutex, atomic writes and a
  recovery copy. Corrupt records are preserved, not replaced with an empty list;
  the native list retains its last readable entries. Removal supports queued
  records missing from the save. Recovery backups reflect intentional removals.
- Verified: real-game metadata/pixel tests, rectangular dimensions, BGRA/DXT1/
  DXT5 and BC7 encoding, all 12 mips, preserved hidden RGB, invalid-image rejection;
  protected-helper round trips on disposable sparse cache/package copies exercise
  appended mips, unchanged original export offsets/sizes and unrelated exports,
  exact primary image channels, opaque body carrier and exact restoration.
  Live delivery tests cover cached startup restore, stable IDs, reconnects,
  duplicate prevention, interrupted-file recovery, concurrent writes and paints.
  A mixed Python/managed writer test retained all 64 records. Six save-bridge
  tests and the frozen offline registration/removal helper passed. The complete
  protected native/managed production build and 4,366-file repair archive passed.
- These checks establish byte correctness and restoration, not live visual
  rendering. The corrected decal still needs the owner's in-game appearance
  check; the specific newly reported pack/car has not yet been supplied. No
  custom texture candidate was applied to the installed game during this fix.
# Items/title recovery button (2026-10-03)

- Current portable release: `release/2.3.2/RocketSwap-2.3.2-items-title-recovery`.
  SHA256 `6162e8477dd374294e8f1dadda8cc7190a634fb5855d0ea2032f93ba583910d8`.
  Previous decal/inventory release archived in `build/RocketSwap-2.3.2-decal-inventory-fix`;
  only the current release and portable manifest remain under release/2.3.2.
- Settings now has **Fix items and titles / Fix connection**, asynchronous with
  persistent result text. Requires closed Rocket League. Verifies/restores only
  title-proxy helper files from the matching repair archive, retaining saved
  selections and spawned inventory. Replaced files/cached runtime load failures
  require an app restart rather than unsafe DLL hot reload.
- New native-host `RepairTitleProxy` export stops this app's worker, checks local
  443/8025 before stale-state cleanup, cleans RocketSwap-owned hosts/trust state,
  flushes DNS via existing cleanup, and retries startup with 45 seconds rather
  than 20. Does not kill port owners or remove another tool's hosts redirect.
  Reports clear next steps for port, permission, DNS, TLS, timeout and other
  failures; raw exception retained solely for consented diagnostics.
- Production protected build, binary validation, reward contract checks and
  4366-file repair archive verification passed. Native fixture verifies targeted
  damaged-file repair, unrelated helper/game-path preservation, idempotency and
  corrupt-archive refusal. Managed safety tests verify occupied ports refuse
  recovery without touching hosts/marker/listener, plus actionable messages.
  Packaged protected export tested through native hostfxr with occupied 443:
  JSON field names, public advice and technical detail preserved (exit 0).
- Successful elevated startup / affected-user recovery still needs a user check.
  Tool shell is not elevated; tests validated failure safety and release boundary.
# Camera layout update (2026-10-03)

- Current portable: `release/2.3.2/RocketSwap-2.3.2-camera-layout`;
  exe SHA256 `a0108c3b8578e3a9479780ac50483c7ac75d453db63b06f42ac98299aa9239e9`.
  Prior items/title-recovery release moved to `build/RocketSwap-2.3.2-items-title-recovery`.
- Camera page now uses a compact enable row, responsive range cards grouped as
  Position & view / Camera movement, and readable Apply in game instructions.
  Removed oversized empty wrapper and implementation jargon; all seven limits
  and the existing toggle behavior are retained. Cards wrap into 2/1 columns
  at smaller widths; copy wraps and long content scrolls.
- Native production build passed binary/runtime and reward smoke validation.
  Packaged with the previous protected helpers unchanged; matching 4366-file
  repair archive verified. No live native UI screenshot was taken this turn.
# Session-scoped Discord menu ticker (2026-10-03)

- User clarified the lingering advertisement is the **Join the Discord ticker
  in the main menu**, not an intro image or cached ribbon. Root cause was the
  persistently installed `GFxShell_SF.upk` menu patch, with no stock restore.
- Current release: `release/2.3.2/RocketSwap-2.3.2-menu-ad-session-fix`, exe SHA256
  `75e76668df700c430cd339f15293a69186b2edd462ce3e3670490700e3750622`.
  Prior camera-layout release archived under build; only one portable remains.
- Native launch now requires a ready detached menu-cleanup watcher before
  installing the ticker. Failed launch rolls back it; game exit and app shutdown
  restore the verified original. Constructor recovers an old persistent ticker
  when the game is closed, or arms cleanup if already running.
- New title-helper `watch-menu`/`restore-menu` modes use MenuTickerRecovery.
  Exact known ticker/original SHA256 guards, atomic staging, live recheck and
  closed-game guard preserve updates, third-party menus and verified backups.
  Watcher covers parent exit/crash, game exit, and abandoned launch. It waits
  for the existing Rank.Owner mutex so season-reward rollback cannot reinsert
  the ticker afterward. No WebCache purge or intro-logo behavior change.
- Production build, runtime/reward smoke checks and 4366-file archive passed.
  Final helper republished/protected after rank coordination fix, then replaced
  in release; matching repair ZIP rebuilt and verified. Protected fixture tests
  cover ready handshake, app-death restoration, rank coordination, byte-exact
  restore/idempotency and unknown menu preservation. Native items/title repair
  export still passes the occupied-port JSON contract check.
- Existing local installed Epic menu restored using final packaged helper with
  game/app closed. Verified SHA256 now stock original
  `7586ff859040eb3e9008351a825bc72381fd07f8a79cc68370c59b68c7684118`.
  Live Rocket League launch/display has not been tested this turn.
