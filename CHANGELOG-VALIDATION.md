# v2.4.0 changelog validation

Compared on October 4, 2026:

- Baseline: the `ROCKETSWAP 4.0` snapshot, whose CMake project version is 2.3.2.
- Candidate: the `RocketSwap 5.0` snapshot, whose CMake project version is 2.4.0.

The comparison covered 561 baseline and 631 candidate source, catalog, image, and project/documentation files, excluding generated build directories and dependencies. It recorded 159 differing entries, including line-ending/encoding-only differences. Unified source diffs and the comparison inventory are saved in the local audit folder linked below. This is a source comparison, not a new live Rocket League play test.

## Partner's list

| Reported change | Comparison result and evidence | Changelog wording |
| --- | --- | --- |
| Custom quick chats and sounds | Confirmed. New native quick-chat and sound services/pages; global/team channels, keyboard/controller bindings, MP3 import/preview, flip-reset/Standard explosion replacements and crossbar playback. | Added custom quick chats and custom sounds; Standard explosion requirement retained. |
| Donate page and Heroic image | Confirmed. New Donate page/supporter artwork and `heroic.png`; LaunchPage now loads the image. Heroic itself already existed in the baseline. | Added Donate page and Heroic launcher artwork, without claiming new launcher support. |
| Consistent equip pages | Confirmed in code. Equip Items and item swapping have layout/control changes; title-swap search and Revert all were added. | Refreshed layouts and controls. Visual consistency is an editorial judgment; no new screenshot comparison was performed. |
| Improved icons | Confirmed. New Heart and Presets icons, changed Misc and notification icons, and player-platform artwork. | Names the affected icons. |
| New paints | Confirmed, qualified. New spawn-paint catalog and compatibility masks provide paint IDs 14–18: Gold, Rose Gold, White Gold, Onyx, Platinum. Unsupported product/paint combinations are rejected. | Experimental paints for compatible spawned items, not universal paints or item-swap support. |
| Repair tools / Fix connection | Confirmed. Settings adds Fix connection; native targeted helper repair and managed connection recovery provide persistent actionable results. Overlay repair now has a field-preserving Revert path. | Names the button, purpose, and closed-game requirement. |
| Spawned-item recovery | Confirmed. A local registry with backup/locking was added; saved items are restored on each connection, with stable IDs and duplicate prevention. | Restoration after restarts/reconnects and recovery from interrupted writes. |
| Custom decals | Confirmed. Tagged texture metadata replaces size guesses; all supported mips, BC7, hidden RGB/alpha handling, invalid-image refusal and restored original redirects are covered by changed code and existing fixtures. | Texture formats, mip levels, transparency, artwork validation and restoration. No claim that every car/pack renders correctly. |
| Lobby selection | Confirmed. Native Lobby UI and proxy use a final ten-arena allowlist. Disconnected legacy choices are rejected. | Ten supported backgrounds and restart requirement. Removed experimental night-arena/menu-font features are excluded. |
| Presets, Titles, Camera | Confirmed. Presets adds export/import preview/library search. Titles adds direct Spawn action and clearer swap flow. Camera is reorganized into grouped cards; its existing limits are retained. | Describes actual controls/layout changes, without claiming newly increased camera limits. |
| Lingering Discord advertisement | Confirmed in code. Session cleanup watcher, failed-launch rollback, game-exit/app-shutdown restoration and startup recovery replace a persistently installed menu patch. Existing fixtures exercise exact restore and unknown-file preservation. | Temporary menu advertisement with session restoration; no claim that advertisements were removed entirely. |
| Octane paint disappearing after a goal | Partially confirmed as reported: the changed loadout-response merge restores ProductID/Attributes even when a registered local instance already exists. The new fixture checks Black Octane and Gold Fennec across repeated paint-stripped loadout replies. There is no goal-event condition in this fix and no new live after-goal test. | Fixed painted bodies, including Octane, losing paint during loadout refreshes. The after-goal scenario remains a live verification item. |

## Additional confirmed changes

- Donation reminder: native countdown/modal; first eligible use after upgrading, a full ten-second Close lock, and a random 7–14-day deadline.
- Disabled defaults: four previously enabled overlay defaults are now false; Player Platforms was already false. The launch overlay flag is also false. Loading existing saved settings is unchanged. FPS, input overlays and other optional feature switches were checked separately; their disabled defaults were retained. Menu/start-screen branding and donation reminders are not removed by this change.
- Player Platforms scoreboard overlay: new native platform classification/rendering and four platform images; bots and unknown platforms are omitted.
- MMR session tracking: new per-playlist RankedSession state and confirmed-match completion logic; separate rating baselines/results and account-change resets.
- Optional Constellation/Starfield backgrounds: new renderer and Settings controls; default remains the neutral background.
- Dashboard/update presentation: shared published-feed UI, cached available-version state and a persistent newer-version banner.

## Shipped payload checks

The candidate title-proxy DLL, texture-helper DLL and save-data EXE all differ from the baseline and match the files packaged in `release\2.4.0\RocketSwap-2.4.0`. Heroic artwork and the new paint-support catalog also match the release. Hashes are recorded in payload-comparison.json.

The immediately preceding v2.4.0 build passed native Release compilation, bundled-runtime checks and complete ZIP/file verification. That evidence is retained beside the release. No application code or binary was changed while preparing this changelog, and no new test execution is claimed here.

## Limits and exclusions

- These local files do not publish the app or change the website/in-app published changelog feed. No commit or push was performed.
- Live rendering of every decal/lobby combination, real affected-user connection recovery, and the exact after-goal Octane scenario were not verified in this comparison.
- Prior installer transparency work was in the separate C++ installer project and is excluded from this app-to-app changelog. No Windows Defender false-positive resolution, code signing, or Microsoft sample submission is claimed.
- No speculative menu-font/color customization or removed testing arena is listed as a shipped feature.

## Source evidence

- Comparison inventory and comparison summary.
- [Quick chat](<src/backend/QuickChat.cpp>), [custom sounds](<src/ui/pages/CustomSoundsPage.cpp>), [Donate page](<src/ui/pages/DonationsPage.cpp>), [launcher UI](<src/ui/pages/LaunchPage.cpp>), [icons](<src/ui/theme/Icons.cpp>).
- [Paint compatibility](<src/backend/Types.h>), [paint catalog](<assets/catalog/spawn-paint-support.json>), [repair UI](<src/ui/pages/SettingsPage.cpp>), [repair implementation](<src/backend/LaunchSupport.cpp>).
- [Spawned-item restoration](<tools/TitleProxyHost/LiveProductDelivery.cs>), [loadout paint restoration](<tools/TitleProxyHost/ProductDeliveryRelay.cs>), [Octane/Fennec fixture](<tools/live-spawn-tests/Program.cs>).
- [Decal patcher](<tools/RocketSwapTextureBridge/Patchers/DecalPatcher.cs>), [texture metadata](<tools/RocketSwapTextureBridge/Patchers/TextureMetadata.cs>), [custom-texture UI/restoration](<src/ui/pages/CustomTexturesPage.cpp>).
- [Lobby allowlist](<src/backend/LobbyBackgrounds.h>), [Lobby/Camera pages](<src/ui/pages/MiscellaneousPage.cpp>), [presets](<src/ui/pages/PresetsPage.cpp>), [titles](<src/ui/pages/TitlesPage.cpp>), [equipped-item UI](<src/ui/pages/EquipItemsPage.cpp>).
- [Menu-session recovery](<tools/TitleProxyHost/MenuTickerRecovery.cs>), [launch/default overlays](<src/backend/PlaceholderBackend.cpp>), [ranked-session state](<src/backend/RankedSession.h>), [platform overlay runtime](<src/backend/TrackerRuntime.cpp>).
- [Donation countdown](<src/app/DonationReminder.h>), [reminder modal](<src/ui/components/DonationReminderModal.cpp>).

## Paint-picker follow-up (October 4, 2026)

The Items catalogue spawn picker shown in the requested screenshot now puts all 19 paint choices in one Paint appearance grid, with no separate Testing paints panel. Unsupported combinations remain disabled. Normal item swaps retain their existing 14 standard choices. The mistakenly edited Equip Items page was restored byte-for-byte from its pre-edit backup and recompiled. No other application behavior was changed by this correction.

The actual Items catalogue drawing code was rendered offscreen and visually checked at wide and compact widths, including unsupported paints and the unchanged normal-swap picker. Native x64 Release compilation and the bundled runtime/smoke checks passed. The paint entry in RocketSwap-Changelogs/changelog.txt describes the resulting unified picker. No commit or push was performed.
