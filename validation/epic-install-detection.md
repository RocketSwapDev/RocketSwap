# Epic installation detection — local 2.6.0

The reported 2.5.1 installation has Rocket League registered in
`%PROGRAMDATA%/Epic/EpicOnlineServicesShared/InstallHelper/InstalledItems/*.egi`
without the legacy `EpicGamesLauncher/Data/Manifests` directory. The current
2.6.0 source still used only `.item` records, so it inherited the same defect.
Launch-page availability also ignored the valid manually saved game folder,
even though launch preparation itself supported that folder.

`EpicGameInstall.h` now reads the observed InstallHelper `v4` schema
(`artifactId: Sugar`, `state: Installed`, `dir`), retaining legacy `.item`
support and falling back to `UnrealEngineLauncher/LauncherInstalled.dat`.
Each candidate must identify Rocket League and contain both the game executable
and cooked-package directory. Structured JSON parsing handles escaped Unicode
paths; malformed, partial, oversized and unrelated records are skipped.

The Epic availability check also accepts a validated saved game folder when
Windows has an Epic launch-protocol command pointing to an existing executable.
This uses the same saved-folder fallback already used by launch preparation.
No Epic records, registry entries or installed game files are changed. Detection
adds no network requests and does not scan other drives.

Validation passed:

- New native installation contracts: `.egi` without a legacy manifest directory,
  priority over legacy records, legacy and installation-list fallbacks, Unicode
  escapes, invalid schemas/types/paths, incomplete and stale records, oversized
  input, uppercase extensions, and manual-folder availability with and without a
  registered launcher.
- Existing game-folder contracts: direct and nested Epic installs, Steam library
  roots, Unicode paths, platform selection, manual fallback and incomplete installs.
- Read-only detection using this PC's actual Epic metadata found
  `D:/EG/rocketleague`; the registered Epic launcher executable exists.
- Native public 2.6.0 compiled successfully. The local portable executable was
  replaced and its SHA-256 verified against the build output.

Local executable: `release/2.6.0/RocketSwap-2.6.0/RocketSwap.exe`.
Build receipt and prior executable: `build/epic-install-detection-20261101/`.
The affected tester still needs to confirm detection and launch on their PC.
QA.3 and its uploaded ZIP are unchanged; this fix is currently in the local
public-channel 2.6.0 build only. No upload, Git commit or push was performed.
