# Instant Suite single-panel layout — October 24, 2026

All six Instant Suite controls share one rounded panel. The action selector and
delay slider no longer have separate surrounding cards. Control IDs, settings,
save callbacks, spacing and available actions are retained.

The Release application was rebuilt and copied into the current complete local
test folder: `release/2.5.1/RocketSwap-2.5.1-error-fixes/`. Its manifest was
updated and the application hash checked against the build output. Helpers and
their repair archive are unchanged from the two error-fix batches.

Headless previews use the exact current DrawInstantSuite function body and the
application's compiled widgets/fonts. Normal (979px), narrow (560px), and 125%
scaled previews were rendered and visually checked. All controls fit inside the
same panel. Previews and build evidence: `build/instant-suite-layout/`.

The extra `release/Start RocketSwap.lnk` was a shortcut targeting the older
`RocketSwap-2.5.1` executable. It was removed and START HERE.txt now points directly
to the current app. A recoverable copy is in `build/instant-suite-layout-before/`.
The separate `Rocket Swap.exe` remains the compatibility launcher required by
older 1.x updater paths and existing shortcuts.

No installed game files or user settings were changed; no app was launched or
release published during this layout edit.
