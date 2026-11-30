# Catalog refresh and 2.6.0 / QA.4 packages — November 2, 2026

Inputs are the owner-supplied `ProductDump.json`, `TitleDump.json` and
`KeyDump.txt` in a local CodeRed dump folder. They are parsed only
as data. Original input hashes and text-file backups are retained under
`build/catalog-refresh-20261102/`.

The catalog now contains 9,480 products (94 added, 1,287 existing product
metadata rows refreshed), 1,551 selectable titles (6 added), and 1,133 unique
valid AES-256 package keys (23 added to the existing valid key set). Four legacy
title IDs absent from the dump are retained. Empty None/XP title sentinels are
excluded. A trailing tab in the game's Button Masher label is trimmed for TSV
safety. Discord special-role title colors and authorization are unaffected.

Updated files include the main item/title TSVs, paintability, all four helper
item catalogs, all eight helper/source key files, and the item-icon manifest.
Existing unlock methods and icon mappings are preserved. Paintability follows
the supplied per-product flags while retaining historical entries and the
owner-confirmed non-paintable Cosmological exception. Legacy 31-byte malformed
key lines in three old texture-key copies are excluded; every valid existing
key and every supplied key is retained. All synchronized key files contain
the same canonical 32-byte keys.

Forty-eight new item icons were recovered from locally installed game thumbnail
packages. The reader verifies source package hashes before/after reading and
validates generated PNGs. Remaining new items have catalog data but may lack a
dedicated thumbnail when it is not present in this local game installation.
No installed game files were changed.

`tools/update-catalogs-from-dumps.py` provides a manual, dry-run-by-default import.
It validates product/title uniqueness, fields, colors, keys, and package names;
preserves legacy data; and records file hashes/backups on explicit `--apply`.
It adds no client-side updater or network requests. The existing icon reader's
missing PyCryptodome dependency was installed only under this build's temporary
`deps` directory and is not part of either distributable.

Both native variants are compiled separately in Release mode: public `2.6.0`
and private `2.6.0-qa.4`, with a compiled private ID and generated private build
descriptor for QA.4. Required packaged reward-helper checks pass for levels 0
and 8 with wins 10. The isolated controller helper, updater and compatibility
launcher are rebuilt too. All 4,460 repair ZIP entries were rebuilt and verified
against current helper files so Repair cannot restore old catalogs/keys.

Full dump-to-catalog verification, helper-copy equality and key checks passed.
Native launch and overlay contracts passed. Packaging
receipts, ZIP hashes and complete archive verification are recorded under
`build/catalog-refresh-20261102/` when packaging finishes. Local public and
private changelogs include this refresh. Packages remain local; no
publication or Git commit/push is part of this preparation.

Final local packages, with every archived file compared to the staged payload:

| Build | ZIP | Verified files | SHA-256 |
| --- | --- | ---: | --- |
| 2.6.0 | `release/2.6.0/RocketSwap-2.6.0.zip` | 15,522 | `7ed977cb0fda9fd6612daf555dcdf76b3d9d6491ac45aad916fb0d2d03d2f9a5` |
| 2.6.0-qa.4 | `release/2.6.0/2.6.0-qa.4--fd63dbb7d9db861a180c12e013666efe18f98a26b728f542b1f50b55d9e67cbf.zip` | 15,521 | `fd63dbb7d9db861a180c12e013666efe18f98a26b728f542b1f50b55d9e67cbf` |

The two complete portable folders are `RocketSwap-2.6.0-catalog-refresh` and
`RocketSwap-2.6.0-qa.4` beside these archives. Existing running installations
were preserved. Public release metadata was not changed.

