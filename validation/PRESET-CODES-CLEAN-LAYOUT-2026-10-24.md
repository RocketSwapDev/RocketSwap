# Preset codes: compact layout — October 24, 2026

The Preset codes tab now follows the same toolbar, section heading, search field
and saved-row pattern as Spawned items and Item swaps. The permanent destination
panel, two large import/export forms and expanded inline design cards are gone.

The main page has a compact Import code / Export code toolbar and searchable
saved designs. Each row has a car thumbnail, name and short description with
Preview, Copy code and Save to game actions. Narrow layouts stack the actions
under the row title. Existing libraries load directly; legacy expanded metadata
is retained without expanding the new rows.

Import, export, preview and save each use a focused dialog. Preview switches
between Blue/Orange team details and sizes to its item content, with scrolling
for a long loadout. Delete is available in this preview. Save to game is where
the name and actual Garage destination are chosen. It defaults to creating a new
slot each time, and requires the existing replacement checkbox before overwriting
a chosen slot. Game-running refusal appears only where it is relevant.

Export has its own slot selection and defaults to the saved active slot.
Bakkes partial designs inherit from the current saved car when imported, then
remain a resolved full design in the library. The large shared destination
selection is no longer coupled to code export or code preview.

## Validation

The Release app and native decoder contracts built successfully. The local
preview harness links the actual compiled PresetsPage, theme, fonts and widgets
using the same ImGui configuration as the app. Save services and the clipboard
are isolated stubs; no game files, real saves, user settings or system clipboard
were changed by the UI validation.

Mouse-driven checks passed for RocketSwap code import into preview, Bakkes code
import with current-car inheritance, new-slot request, selected-slot replacement
with required confirmation, game-running save refusal, preview-to-save dialog
transition and export selection/copy. These checks validate the requests produced
by the UI; actual save writing remains covered by the previously tested helper.

Normal 1240×700, 560px narrow, 125% scaled, import, preview, export, save and
game-running save screens were rendered and visually inspected. Evidence,
source/binary snapshots, rendering scripts and the seven flow checks are in
`build/preset-ui-cleanup/`. These are code renders with sample data, not a live
application screenshot.

The rebuilt app is in the same complete local test folder:
`release/2.5.1/RocketSwap-2.5.1-error-fixes/`. Only RocketSwap.exe and its
package manifest change. The corrected paint helper, verified repair archive
and other prior fixes remain included. No publication or installed game changes
were performed.
