# RUSHED comparison and security review — October 21, 2026

Compared `67.0 RocketSwap RUSHED` against `6.0 RocketSwap` before making release changes.
The first-party source/tool delta contains 68 additions, 30 modifications and 4 removals.
Generated outputs, portable copies, build caches and local validation output were excluded
from the source inventory. Full lists are in `comparison-6.0.json`; the original changed-source
diff is in `source-comparison.diff`. Executables, DLLs, Python extension modules, scripts,
JARs, ABCs and ZIPs were separately hashed in `executable-comparison.json`.

## Changes

- Native underglow and in-game portrait implementation replace the previous portrait overlay.
- Official persistent online endpoint is preserved; local reward delivery uses a capability-
  protected loopback inbox, game acknowledgements, stable identities, retries and batching.
- Native ping argument patch retains original local measurement and official RPC handling.
- Preset cleanup/replay preserves selected local items and subsequent normal-play edits;
  paint finishes are restored during car respawns. Selected-item validation is separate.
- Name lookup supports the current exact Epic account routes and batched responses. Proxy
  cleanup is leased so an old watchdog cannot overwrite a newer session's settings.
- Certificate signing identity is stored with CurrentUser DPAPI; exact thumbprint ownership
  is checked. Owned-root trust persists by default, with an explicit removal preference.
- Cosmetic preparation caches verify their content and invalidate on changed inputs.

## Security assessment

No malicious behavior was identified in the targeted source review and local antivirus scan.
Windows Defender `4.18.26090.9-0/MpCmdRun.exe` completed a custom scan of the entire RUSHED
folder with remediation disabled, exit code 0: "found no threats."

Reviewed changed network/process/registry/file operations and new runtime patchers, including
HTTP inventory authentication, account response rewriting, certificate ownership/persistence,
proxy restoration ownership, package hash guards, recovery journals and cache validation.
Broader first-party searches found no browser credential collection, miner endpoints,
Defender exclusions/disablement, encoded PowerShell execution, remote process injection or
new unrelated exfiltration endpoint. Existing auth/update, Epic/PsyNet, ratings, workshop and
opt-in diagnostics code is present; diagnostics has an explicit user-consent UI.

Sensitive intended behavior remains: the name-spoof feature uses a local HTTPS proxy and
owned trusted root, and native features patch recognized local game packages. These operations
are feature implementations, not evidence of malware. The retained root-trust default is
recorded in both changelogs. No installed game files or system trust settings were modified
by this review. Certificate tests use generated identities and custom chain validation.

Limits: this is a targeted source review plus local antivirus scanning, not a proof that every
binary/dependency is harmless. Bundled third-party binaries were not exhaustively reverse
engineered. Fresh in-game feature validation was not performed; snapshot validation claims
are attributed to the original owner. Fixture-dependent full game-package tests require
separate local fixtures absent from the share snapshot.

## Release preparation

- Public v2.5.0 remains Unreleased; private v2.5.0-qa.2 is added to the external changelog.
- Compile-time private build ID is bumped to 2.5.0-qa.2; the original portable/ qa.1 remains.
- Production helper rebuilding now includes native cosmetics and NameSpoofBridge, plus
  certificate/name contracts. Java and native-cosmetics resource paths are machine portable.
- A missing ignored preview-natural.save test fixture was copied from the 6.0 baseline.
- The missing PyCryptodome dependency was installed into build/release-venv, not global Python.
- Build/test results and final package hashes are recorded in release-verification.json
  when packaging finishes; production-build.log contains complete local pipeline output.

## Completed release

Production build and packaged contracts passed. The final portable folder also passed
Defender with no threats. ZIP verification decompressed and hash-compared every one of
its 15,476 entries against the portable folder, including CRC checks.

EXE SHA-256: `0efd7bf0b77cec4b1145817f0dbf4af4127db3c2f9466d33dafbaefb3fe64831`

ZIP SHA-256: `11a14f75d724988aca0f6cbc38b311fe57ff5376f2c23097495d9090fd21ca44`

No signing certificate was supplied. The private ZIP was prepared locally and was not
uploaded, published or deployed. Fresh in-game QA remains outstanding.

## Public 2.5.0 follow-up

A separate public build is now prepared at `release/2.5.0/RocketSwap-2.5.0/`.
The production pipeline explicitly clears the private CMake ID for public builds and
accepts `-PrivateBuildId` for QA builds, using separate build/staging directories and
versioned manifests. Both executable Windows version resources were checked.

The public build passed the production gates and Defender scan. `rocketswap.zip`
contains 15,475 entries, all decompressed and SHA-256 compared with the portable folder.
The existing qa.2 executable and ZIP hashes remain unchanged. Nothing was published.

Public EXE SHA-256: `4c2f06a4d362c0beceea18e981d6d9bdda5278ff927f3ebc2fcd5c85d5f1398c`

Public ZIP SHA-256: `7049ee934bb3eb7284d89b71c6b1b8b91a69736d69a6ae63d0f408fcd6d84598`
