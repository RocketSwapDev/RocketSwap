# Reported 2.5.1 errors — October 24, 2026

Local test application: `release/2.5.1/RocketSwap-2.5.1-error-fixes/RocketSwap.exe`.
Keep the complete adjacent assets folder and launchers. The compiled version is
still 2.5.1. This folder is a local test build; nothing was uploaded or deployed.
The previous ready-to-run folder remains unchanged.

## Findings and changes

| Report | Finding | Change and remaining limit |
| --- | --- | --- |
| RS-G02 / previous game session | Startup unconditionally diagnosed a past game exit, even with no evidence of an earlier game session. Log discovery only searched USERPROFILE/Documents. | Use the Windows Documents known folder plus profile/OneDrive fallbacks. Inspect the newest log across those locations, accept uppercase extensions, and exclude stale logs after an observed launch. Historical reports now require a fatal marker after the latest shutdown/session-start marker, and are skipped while the game is running. Missing logs no longer create a past-crash report at every app startup. This does not establish the cause of any actual remote game crash. |
| RS-H01 / cleanup deferred until game closes | Title service eagerly started a fresh relay when RS was opened after the game. The new relay reached a cleanup routine that correctly refused to change an active game. | Skip automatic preparation while the game is running. Both native bridge and relay guard fresh startup before cleanup, returning instructions to close the game and relaunch through RS. Existing relay configuration reloads remain available during play. |
| Duplicate RS-H01 reports for the same startup failure | A synchronous bridge failure also raised the background helper-error signal. | The synchronous caller reports startup failures once; independent background failures still raise the signal. |
| TLS authentication error / RS-H01 | The handshake handler retained only the outer exception message. Separately, startup success was decided from a shared last-error string that unrelated TLS requests could modify. | Startup now uses the readiness result. Preserve the full TLS exception chain and give connection-specific recovery advice. The original authentication failure cannot be identified from the supplied outer exception alone; no trust validation was weakened. |
| RS-R02 / car-color backup retained | Color recovery rejected any live package different from its original/applied pair, including an exact supported stock file already restored by another recovery or game verification. | Recognize only the two exact stock revisions already supported by the appearance helper. Verify the saved backup, leave the stock file untouched, and archive the old journal/backup before allowing another session. Share the appearance recovery mutex to serialize competing color/appearance recovery. Unknown hashes and corrupt backups still fail safely and retain evidence. This does not establish which recovery or external change occurred on the reporting PC. |
| Session cleanup / Errno 22 | The report omitted the failing operation. The pre-fix cleanup can be reproduced failing with this exact errno when Windows CopyFile2 rejects an optional metadata copy. | Use byte copies for transaction backups and unchanged staging files; mandatory save modification-time preservation and hash/concurrency checks remain. The regression reproduces the old failure and passes with the fix. This is a reproduced failure mode, not proof that it caused the remote report. Helper failures now retain the traceback so a future report identifies the actual operation. |
| Missing file / RS-F01 | The withheld path prevents identifying which file was missing. Cache cleanup also required disposable branded cache files to remain present. | Treat a deleted branded WebCache file as already cleaned rather than recreating it. A missing backup for a still-branded file produces a specific recovery failure and retains its journal. Keep full error context in reports, and map Windows missing-path errors safely. Other missing game/helper/custom files still require their actual path or new technical report. |

## Follow-up reports and second batch

The same local test folder now contains both batches of fixes. Its manifest has
`followupBatch: 2`; version remains 2.5.1. No publication or deployment occurred.

| Report | Relationship to earlier reports | Follow-up |
| --- | --- | --- |
| @oj / Previous game session / RS-G02 | Same no-log error family as the first batch. | Covered by the corrected log search and evidence requirement. It still does not establish that the game crashed. |
| @vrgseli / Launch / RS-R02 | Same color recovery conflict as the first batch. | Keep the conservative stock-recovery handling. Unknown conflicts now include current/original/applied hashes in the technical evidence; no unknown package is overwritten. |
| @astrx / Items and titles / reset connection | New transport failure; the shared RS-H01 code does not imply the earlier TLS/trust cause. | Track whether failure occurred during local read/write, TLS handshake or upstream fetching. A confirmed local client reset is treated as a disconnected game connection. Retry a reset upstream once for non-RPC GET only, rebuilding the request and disposing any incomplete response. POST/RPC, authentication and cancellation errors are not replayed. Persistent upstream failures remain errors with the stage and exception chain. The original report has no stage, so its endpoint/cause remains unconfirmed. |
| @Jayden / Items and titles / file lock | Distinct from TLS. The bridge repeatedly read the settings file and could fail outside its protected reload loop after signaling startup readiness. | Read one initial snapshot, permit replacement while readers are open, retry temporary locks, and keep the existing relay/config active when reload is temporarily blocked. Native settings saves now use ReplaceFile for an existing file and keep the old file on sharing failures. A short retry handles temporary blockers. A recovery copy is retained for unusual replacement failures. |
| @oj / Launch / RS-L04 | New evidence of preparation AND recovery failing. The old code discarded both causes. | Preserve both error messages and the swap helper's exception chain, including after the status refresh. Preserve an actionable public error separately from its private technical cause. This improves diagnosis; the original item/package/permission failure cannot be established from the supplied generic message. |
| @Straz. / Session cleanup / generic fallback | Insufficient evidence to equate it with the earlier Errno 22 or missing-file case. | Parse a valid helper response alongside library warnings. Capture unknown/malformed/empty helper responses with the exit code and bounded output. Unexpected Python exceptions now return structured failure JSON with their traceback. Failed or crashed helpers never become successful cleanups. A malformed disposable journal reproduced the former unstructured exception path; that is not proof of the reporting user's cause. |

The file-replacement choice follows Microsoft's
[ReplaceFile documentation](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-replacefilew)
and a local reproduction of open-handle replacement failure. The related
[dotnet/runtime report](https://github.com/dotnet/runtime/issues/114230) documents
the MoveFileEx/File.Move behavior; the implementation was verified locally.

Additional checks passed: native locked-file retention/retry/replacement,
noisy helper JSON, crash/empty-output refusal, both rollback causes and public
privacy; source bridge startup/reload with actual exclusive locks; final protected
config-reader lock retry/cancellation; reset retry limits and request classification;
rebuilt swap-helper recovery fixtures; rebuilt frozen inventory/preset/watchdog
fixtures; and frozen unexpected-cleanup/hash-rich color-conflict reporting.

## Verification

- 23 save/session/discovery/registry Python tests passed (35 together with colors).
- 12 color settings/reader/recovery Python tests passed.
- Startup bridge fixture passed: running-game refusal without cleanup, no duplicate
  synchronous report, readiness independent of a TLS request error, existing live
  reload, and running-game cleanup refusal. The fixture starts no real relay.
- Native Release application compiled. Log discovery/history, public-error
  privacy/idempotence, and launch rollback contract executables passed.
- Rebuilt frozen save helper passed inventory apply/repeat/cleanup, stable IDs,
  paints/titles, pending rewards, three preset/relaunch cycles, save ordering,
  watcher readiness and independent watcher survival.
- Rebuilt frozen color helper passed legacy and independent palette edits,
  untouched boxes, exact restoration, already-restored-stock recovery with
  archived evidence, and a subsequent apply/restore cycle.
- Frozen missing-save failure confirmed to contain the operation/exception chain.
- Final protected title assembly passed saved item/title serialization, local
  account scope, duplicate refusal, opponent-title preservation, cross-process
  ownership and crash-recovery fixtures. Native runtime exports loaded.
- Complete local test folder includes updated helpers and its rebuilt,
  hash-verified repair archive (4,470 helper files). Key output hashes are in
  package-manifest.json. All 1,204 rebuilt app/helper files were compared to
  staging; 14,238 other baseline files were hash-verified unchanged, and no files
  from the baseline payload were lost. Runtime headers,
  season-reward smoke tests and final-folder title exports also passed.

The broader save suite encountered the existing absent
`tools/SaveDataBridge/preview-natural.save` fixture: 10 preset tests could not run
and two optional tests were not requested. The separate synthetic frozen preset
tests above passed; this is not a claim that the missing-fixture tests passed.

All package/save edits during verification used disposable copies. No installed
game files, real user saves, system hosts entries or trusted certificates were
modified. Affected-user game launches and the original TLS failure still require
live confirmation. No version publication, deployment, commit or push
was performed. This workspace has no Git metadata.

Build logs, pre-change source snapshots and reproduction scripts are retained in
`build/errors-2026-10-24/`. Source assets contain the rebuilt helpers
for subsequent builds; the test folder contains the protected title assembly.
