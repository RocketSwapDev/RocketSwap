# Custom palette deletion and Pictures profile-card layout

Remove now saves the remaining primary and secondary custom rows immediately through the existing version-2 palette file. Failed writes restore the pre-delete UI rows and report an error. Successful writes update the page's observed file timestamp so other embedded palette views reload the saved state.

Restore default now writes explicit empty rows and overrides instead of removing car-colors.txt. The existing read-from-game recovery path is used only when no palette file exists, so removed/default rows cannot be silently recovered from an old game session. Failed default saves restore the previous draft.

Copied the Pictures Sidebar layout while retaining version 2.6.0.

Validation: native x64 Release build passed. Palette store contracts passed deletion-and-reload, explicit empty defaults and preservation of prior settings after a failed write. The release executable SHA-256 matches the compiled app and both release manifests were updated.

No existing user color rows were deleted by this repair. Remove unwanted rows in the updated app; Remove now saves them without requiring Save palette. Existing explicit palette edits still use Save palette.

Release: release/2.6.0/RocketSwap-2.6.0/RocketSwap.exe
Backups: build/palette-profile-fix-backup
Nothing was published.
