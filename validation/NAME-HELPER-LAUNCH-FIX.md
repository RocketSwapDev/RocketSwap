# Name helper readiness failure — October 22, 2026

Reported public 2.5.1 message: "The local Epic display helper stopped before
becoming ready (exit code 1)."

The user's NameSpoofing profile contained a saved `root-identity.dpapi` but no
`created-root.thumbprint`. The helper starts before sending the game-launch URI.
Its strict identity loader therefore throws "The saved certificate has no
ownership marker", startup returns 1, and the game launch is aborted. Why the
marker disappeared has not been established. The bounded status showed a stopped
helper with no routed requests. No raw account, credential or certificate key
contents were collected.

The original protected shipped DLL reproduced this exact guard failure using
only a synthetic identity file with no marker. The repair is startup-specific:
while the existing name-proxy lease is held, preserve the orphaned encrypted file
under `NameSpoofing/Recovery/`, then use ordinary fresh identity creation and
Windows trust approval. Do not load the orphan, fabricate an ownership marker,
reuse a same-subject certificate, or remove an unverified root.

Existing marked identities follow the original strict loader. Missing/mismatched
ownership verification and cleanup rules remain in force. The loader itself
still rejects a saved identity without its marker; cleanup does not perform this
startup recovery. The normal new-certificate approval prompt may appear on the
user's next launch. The user's real encrypted file was not copied into the
workspace, decrypted, moved or reset by this investigation.

Source: `CertificateIdentityStore.PrepareForStartup` and the startup path in
`NameSpoofingProxy.EnsureRootCertificate`.

Validation:

- Original protected DLL: exact missing-marker failure on an isolated fixture.
- New source and protected DLL: preserve orphan bytes exactly, idempotent retry,
  no invented marker, existing marked identities untouched, strict Load refusal.
- Existing identity suite: exact identity comparison, three fresh processes reuse
  the same DPAPI-protected root/signing key, mismatched ownership rejected. No
  Windows trust stores were modified by these tests.
- Final staged runtime/header and frozen reward checks pass.
- Matching repair archive rebuilt and verified against all 4,475 helper files.
- Defender scan of the corrected payload: no threats found.
- Full corrected ZIP is read back and every entry hash checked before promotion.
- Release changes are restricted to the Name Spoofer folder and repair archive;
  RocketSwap.exe and other feature helpers retain their previous bytes.

Persistent regression project: `tools/name-certificate-recovery-tests/Tests.csproj`.
Arguments: helper DLL path, a new disposable fixture folder, and optional `before`
to reproduce the old failure. Tests load the DLL structurally after protection;
they do not run the actual proxy, create a listener or change the trust store.

Updated outputs remain `release/2.5.1/RocketSwap-2.5.1/` and
`release/2.5.1/rocketswap.zip`. Previous helpers, repair archive, ZIP and source
are preserved under `build/name-launch-fix/backups/`. Evidence and hashes are in
`build/name-launch-fix/` and `release/2.5.1/release-verification.json`.

The user's next real launch is still required to confirm Windows trust approval
and successful game startup. No upload, deployment, commit or push was performed.
