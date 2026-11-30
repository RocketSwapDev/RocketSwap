Font portability fix — November 1, 2026.

Typography no longer assumes Windows is installed at `C:/Windows`. It resolves
the Fonts known folder through Windows, with GetWindowsDirectoryW as a fallback.
The preferred Arial/Segoe style is retained. Each missing face falls back to its
bundled Inter equivalent, then to an alternative system face. If no external
regular face is available, ImGui's embedded font initializes the interface.
Asset-folder paths are decoded as UTF-8.

The native font contracts exercise the production font loader in a headless
ImGui context. Relocated/Unicode system-font directories, missing system fonts,
per-face fallbacks, the complete absence of external font files and production
style initialization all pass. No full application or game session was started.
The public-channel native 2.6.0 build compiles successfully.

The existing local portable executable is refreshed under
`release/2.6.0/RocketSwap-2.6.0/`, and its release manifests are refreshed to the
new executable's SHA-256 and size. The original executable and manifests are
preserved under the parent workspace's `review/storm-new-pfp-20261101/` directory.
This addresses the identified font portability defect; it does not claim that
every possible PC, OS, driver or game revision has been tested.

The prior handoff manifest's 21 missing entries were obsolete version references:
10 avatar-helper cryptography 50.0.1 metadata files (50.0.0 is supplied), 10
reward-helper cryptography 50.0.0 metadata files (50.0.1 is supplied), and a
version-named .NET diagnostic DLL superseded by a newer supplied version. The
canonical mscordaccore.dll is also present. None requires copying an obsolete
runtime into the application. A complete path list is saved in the parent
workspace's `review/storm-new-pfp-20261101/missing-files.md`.

The handoff checksum manifest is regenerated from the actual files using the
developer-handoff inclusion/exclusion rules, then independently checked. The old
manifest is retained with the review evidence. SHA-256 manifests provide file
integrity, not authentication of the author's identity or a malware guarantee.

No QA package, upload, Git commit or push is performed for this fix.
