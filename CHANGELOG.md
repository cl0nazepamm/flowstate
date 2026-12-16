# Changelog

## 1.6.1 - 2026-12-17

### Changed

- flowstate's input controls now stand down while another CloneTools tool owns the viewport input: while Light Salvo Mode is on, the mouse side buttons, modifier + mouse wheel tuning, and `Tab` pass through to it (Light Salvo steps through lights with Mouse4 / Mouse5). The tool signals this with the `CloneTools.ToolActive` property on the 3ds Max main window; a flowstate drag already in progress still ends on release.

### Compatibility

- Verified Release builds against the 3ds Max 2024, 2025, 2026, and 2027 SDKs.

## 1.6.0 - 2026-12-15

### Added

- Added modifier + mouse wheel tuning over viewports (`Ctrl`, `Shift`, or `Alt` + wheel): adjusts open caddy items via `IBaseGrip`, retunes the most recent Editable Poly operation while it is still the newest undo entry, and steps primitive segments during creation.
- Added a new PySide6/PySide2 configuration panel (`flowstate_config_ui.py` + `flowstate_logo.svg`) launched by `flowstate_config.ms`, with automatic fallback to the legacy WinForms UI when unavailable.
- Added rollout-aware parameter sections, toggle switches, choice/radio rows, and disabled-state rendering to the Floating Modifier Stack panel, driven by 3ds Max parameter block descriptors and dialog templates.

### Changed

- Restored Editable Poly operation takeover in the Floating Modifier Stack on top of the retune mechanism, working with Enable Caddy Controls either on or off and preserving dragged operation values across undo/reapply.
- Displayed angle, percentage, and color-channel parameters in human-readable units (degrees, percent, 0–255) matching 3ds Max spinners.

### Fixed

- Fixed a crash on 3ds Max exit (`0xc0000374` heap corruption in `ActionManager::CleanUp`) caused by allocating the plugin's `ActionTable` as a function-local static instead of on the heap.

### Compatibility

- Verified Release builds against the 3ds Max 2024, 2025, 2026, and 2027 SDKs.

## 1.5.2 - 2026-10-28

### Fixed

- The floating panel's modifier search now lists only modifiers Max can insert at the current stack item, matching the native modifier list (no Extrude above a Shell). The list updates when you pick another stack item while searching.
- Modifiers whose names contain spaces, such as Face Extrude, can be added from the search list, quick buttons and Macro Search. Classes are now resolved by class ID instead of by name.
- Typing in the modifier search switches the command panel to Modify once, and switches it back if you cancel the search with Esc or by clearing the text.
- A modifier the modify panel rejects at a stack item below the top is no longer added to the top of the stack instead. The search and quick buttons show a message when an add fails.
- Adding a modifier from the floating panel is a single "Add Modifier" undo step and counts every selected object, as Macro Search already did.
- The first Tab in a session no longer stalls before the shader palette appears. The shader and map list, which loads every deferred material and map plugin and parses the OSL folders, is now built once 3ds Max finishes starting. Classes registered later, such as scripted materials, are picked up the next time the palette opens.
- Closing the shader palette with Tab, Esc, the close button or by inserting a shader returns focus to the window it was opened from, so Tab toggles it repeatedly from the Slate Material Editor. Previously focus fell back to the main 3ds Max window and the next Tab did nothing.
- Double-clicking a shader no longer leaves focus in a viewport. The palette closed on the second press, so the button release fell through to whatever was under it; where the palette overlapped a viewport, that viewport took focus from SME. The palette now waits for the release. Materials with Qt parameter panels, such as Standard and Physical, happened to hide the problem.

### Compatibility

- Verified Release builds against the 3ds Max 2024, 2025, 2026, and 2027 SDKs.

## 1.5.1 - 2026-09-22

### Changed

- Replaced the floating panel's Macro Search button with saved, DPI-aware UI scaling.

### Fixed

- Fixed crashes when moving modifiers up or down the stack while preserving modifier local data.
- Fixed parameter targeting and expand/collapse state for duplicate modifiers.
- Preserved list scroll position after parameter edits and refreshes.
- Fixed repeated edits on shared instances and invalid numeric input.

### Compatibility

- Verified Release builds against the 3ds Max 2024, 2025, 2026, and 2027 SDKs.

## 1.5.0 - 2026-08-04

### Added

- Added a Force reload list command to the header menu. It re-parses the class directory, OSL folders, and scene materials in place — no 3ds Max restart — so newly loaded plugins, edited shader metadata, and reorganized OSL folders show up immediately. (Max itself still registers brand-new .osl files only at startup.)

### Changed

- Categories now mirror the Slate material browser. Classes that publish `IMaterialBrowserEntryInfo` (the browser's own grouping source) show exactly that group; legacy stock maps that predate the interface have their 1990s category tokens translated to the browser's current groups (General, Scanline) instead of showing raw COMP/COLMOD/2D/ENV strings.
- OSL shader categories are matched by the shader name declared inside each .osl file, not the filename — about 15% of the stock library declares a different name (ColorCorrect.osl registers as UberColorCorrect). Subfolders of the OSL directories become categories, unmatched OSL shaders fall back to "OSL", and the generic OSL Map host is listed under OSL instead of "Autodesk".

### Fixed

- Native maps can no longer be miscategorized as OSL. Only classes actually registered by the OSL plugin (OSL_ internal names) receive folder-scan categories, so the standard Composite map no longer collides with Composite.osl.
- iToo entries no longer display as "Itoo Software". iToo's ClassDesc returns the company name from both name virtuals after its DLL loads; names are now vetted against category strings and fall back to the class directory's registration-time names, restoring Forest Color, RailClone Color, Forest Material, and Forest Edge.
- The hidden Slate slot placeholders (NoMaterial / NoTexture, both displayed as "None") are excluded from the list.
- Stock Autodesk materials no longer show empty or junk categories. Their live ClassDesc reports an empty or meaningless token (Blend/Composite: empty, Architectural: "Material", Physical: "Physical"), so category resolution now falls back to the class directory and files them the way the browser does: General for the compound and modern materials, Scanline for Standard (Legacy), Raytrace, Architectural, and Advanced Lighting Override.
- V-Ray materials and maps are grouped under a V-Ray category. Chaos publishes no browser grouping and tags everything "standard".

### Compatibility

- Verified Release builds against the 3ds Max 2024, 2025, 2026, and 2027 SDKs.

## 1.4.1 - 2026-08-01

### Added

- Added a Persistent search toggle to the header menu. The palette reopens with the last query intact and restores it after a 3ds Max restart, with the text pre-selected so typing still replaces it in one keystroke.
- Added a Keep panel open toggle to the header menu. The palette no longer closes when it loses focus or after assigning a material or map, so you can drop several shaders in a row.

### Changed

- The palette hands 3ds Max its keyboard shortcuts back whenever Max takes focus, and reclaims them on reactivation, so Keep panel open never swallows viewport hotkeys.
- Both toggles persist through `PSPersistSearch`, `PSKeepOpen`, and `PSSearch` in `FlowState.cfg`. The query is flushed on close rather than on every keystroke.

### Fixed

- Tab now closes the shader palette while the palette itself has focus, instead of only toggling from the Slate Material Editor. Keep panel open made this obvious, since the palette never gives focus back on its own. Renaming a brick still leaves Tab inert so a half-typed name is not lost.

### Compatibility

- Verified Release builds against the 3ds Max 2024, 2025, 2026, and 2027 SDKs.

## 1.4.0 - 2026-07-31

### Added

- Added a Favorites filter that composes with the Materials, Maps, and Scene filters.
- Added automatic palette compaction for small lists
- Added a compact header menu
- Added persistent brick reordering with middle-button drag.
- Added debounce to bitmap preview (eliminates any possible lag when previewing high resolution bitmaps)

### Changed

- Right-click favorites are sorted alphabetically and grouped at the start of the normal results list.
- Brick favorites remain visible in the brick strip and keep their diamond indicator, but no longer duplicate themselves in the Favorites filter or at the start of the results list.
- Pinning or unpinning an item now preserves the current selection and scroll position.
- Brick controls now use left-click to activate, left-drag to create/drop, middle-click to remove, middle-drag to reorder, and right-click to rename.

### Fixed

- Eliminated duplicate favorites such as repeated Composite maps by using stable class and scene identities, deduplicating all favorite views, and migrating legacy saved entries.
- Fixed compact lists briefly scrolling or snapping when keyboard navigation reached the last item.
- Fixed the scrollbar reappearing on the final row of a list that did not actually overflow.
- Fixed the results list jumping back to the start after pinning an item.
- Fixed a 3ds Max crash caused by releasing a brick drag over FlowState's own controls. FlowState windows and the preview popup are never probed as Max drag-and-drop targets.
- Made brick capture cancellation and button recreation safe during reorder, removal, palette deactivation, and interrupted mouse gestures.

### Compatibility

- Verified Release builds against the 3ds Max 2024, 2025, 2026, and 2027 SDKs.
