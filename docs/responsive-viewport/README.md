# Responsive viewport implementation analysis

Build a browser viewport that fills the available space, keeps text and the HUD readable, and preserves visible characters and monsters using the existing art. The change is frontend rendering and layout work. Original asset media, gameplay coordinates, physics, packet formats, and backend behavior stay in their existing units.

Analysis baseline: frontend commit `cbee22b`, branch `codex/responsive-viewport`. Findings below describe that baseline; generated packets/counts reflect the current checkout. See [coordination progress](progress.md) for implementation, root review and verification results. Three Luna agents reviewed the original rendering/text, HUD/windows, and world/screens analysis; their findings were checked against source before inclusion.

## Scope and line counts

`plan.json` lists every identified implementation candidate, focused source range, read-only dependency, relevant regression, and proposed new test. `pack.mjs` reads those ranges from the checkout and produces exact physical and nonblank line counts, a file inventory, shared-file ownership, and twelve self-contained Luna packets.

Run from the frontend repository:

```sh
node docs/responsive-viewport/pack.mjs
node docs/responsive-viewport/pack.mjs --check
```

Results are under `build/responsive-viewport/`. Open `index.md` for slice counts/order, `files.csv` for unique file counts and ownership, and `compatibility.csv` for test doubles that constrain shared API changes. Each numbered Markdown file is a separate handoff with the contract and the exact source excerpts for that slice.

Physical lines include comments and blank lines. Nonblank lines include comments. Focus LOC is the union of the selected ranges, not a prediction of changed lines. Full-file LOC measures file size; context LOC includes read-only dependencies and tests. A file reused by several slices is counted once in the unique totals. New implementation/test lines cannot be measured before implementation; proposed new test files have zero current LOC. Conditional files are explicitly separate from planned edit files.

Regenerate after each completed slice. Packets contain a source revision and per-file SHA-256 fingerprints; `--check` fails if a source file, range, plan, contract, or generated packet is stale. A fresh copy of the changed public interfaces must accompany every downstream handoff. Do not reuse the original numeric ranges after upstream edits without reviewing and refreshing `plan.json`.

## Engineering contract

The behavioral contract is in `contract.md` and is embedded in each packet. Slices 01 and 02 establish the shared metrics/projection interfaces. Prototype sizing and remaining runtime calibration are recorded in `progress.md`.

Use one shared metrics model for CSS size, framebuffer pixels, UI logical size, and world logical size. Preserve `Constants::viewwidth()` / `viewheight()` as UI logical dimensions for existing UI callers; migrate camera/background consumers to explicit world dimensions. Physical framebuffer sizes must not pass through signed 16-bit logical-coordinate fields.

Prefer ordered world/UI ranges in the existing command buffer, with one frame clear and one final fade overlay. A second call to the current `GraphicsGL::flush` would clear the earlier pass. Preserve the locked frame used for map transitions. Screen-centered map effects belong to the UI projection even though `Stage::draw` currently submits them with world content.

Raster density and apparent text size are different. A stable 4x glyph atlas covers the prototype density/zoom caps while keeping base measurement, caret movement, wrapping, clipping, and hitboxes in logical units. Bitmap artwork uses pixel-aware filtering with per-quad atlas bounds and alpha-aware interpolation; original asset pixels remain unchanged. Font coverage keeps its existing bilinear sampling. The fixed atlas preserves cached and queued glyph references through resize and fades.

## Work order and shared ownership

1. Surface metrics and input normalization.
2. World/UI rendering boundaries and NPC input mapping.
3. Font density and text layout cache behavior.
4. World camera, backgrounds, and screen effects.
5. UI resize delivery and floating windows.
6. Chat, buffs, quest tracker, and notifications.
7. Status bar values, HUD composition, and menus.
8. Readable quick-slot labels in the HUD and editor.
9. Minimap resizing and tooltip placement.
10. Login/world-selection screens and login dialogs.
11. Character selection and creation.
12. Cash shop, cash dialogs, and MTS.

The root integrator owns shared-file scheduling and test registration. Do not run agents concurrently on `GraphicsGL.*`, `Window.*`, `Constants.h`, `Stage.*`, `UIStatusBar.*`, or `tests/CMakeLists.txt`. Independent slices may share this checkout with disjoint ownership after their upstream interfaces are stable. The generated overlap table identifies file conflicts. A slice owns only its assigned ranges. All expensive builds run sequentially with bounded workers.

Send a Luna implementation agent only its current packet, checkout path, assigned branch/worktree, and the root's concrete assignment. Use a fresh agent with no conversation fork. The packet supplies the relevant context; do not attach the entire analysis, other slices, backend source, asset archives, or unrelated repository history. A packet marked as dependent on unfinished work is a planning handoff, not authorization to invent that upstream interface.

## Findings that affect the design

- `web/index.html` and the WASM framebuffer callback each enforce 800×600. Browser resize currently changes CSS scaling and preserves 4:3.
- The local generated runtime's `Browser.calculateMouseCoords` multiplies DOM coordinates by `canvas.width / rect.width` and its height equivalent. The GLFW mouse callback forwards those resulting coordinates. Do not assume callbacks are CSS pixels or divide by DPR twice. Recheck the rebuilt runtime; the generated file is local evidence, not a source-level API guarantee.
- World and UI quads are submitted together at frame end. The current shader uses one `screensize`; CPU culling also uses that screen rectangle. All must agree on the selected logical space.
- Both UI state dispatchers notify only active elements on resize. Reopening an existing inactive panel can expose stale layout. New elements already get the current dimensions when inserted.
- Game toggles reuse an existing panel. Login insertion normally destroys/recreates a panel, but creation cancel directly reactivates retained character selection. Both retained-element paths need fresh dimensions.
- NPC dialogue's existing layout runs inside state-resetting `set_dialogue`. Extract a layout-only resize path; calling the setter would reset live selection/scroll state.
- StatusBar2 background artwork is 1366×85, but the status bar uses x=512 and only recalculates y. HP/MP/EXP/level values and most quick-slot labels are bitmap glyphs. Changing the font renderer cannot sharpen those glyphs.
- The minimap already includes its NPC extension in `dimension`. Its dimension-changing paths do not call `keep_on_screen`; fix post-expansion reachability rather than inventing a missing dimension calculation.
- Character-selection actors, empty slots, and character-info positions include absolute coordinates outside the base sprite list. Moving `UIElement::position` alone will not relocate the entire scene.
- Cash shop and MTS center an authored 800×600 content panel and paint a viewport-sized backdrop. They need responsive composition, not another global stretch.
- Camera smoothing currently depends on viewport width/height. Changing visible map dimensions should not silently change follow timing. Small-map centering, resize clamping, and spawn initialization need explicit checks.
- Existing graphics/font test doubles can check logical behavior, but they do not exercise WebGL, the actual FreeType atlas, browser DPR, or screenshot sharpness.

## Calibration and acceptance

The root must calibrate world zoom and UI size in a playable prototype, using a 1920×1080 CSS viewport at DPR 1 as a reference. For comparison only, 2× world scale exposes 960×540 map units and makes a 37-pixel monster 74 CSS pixels wide; a 1.5× UI scale displays an 11-unit font at about 16.5 CSS pixels. These examples are not approved defaults. Choose the smallest desktop viewport, rendering pixel budget, and readable scale before declaring the foundation complete. No settings UI or persistent scale preference is part of this work.

Verify 1366×768, 1920×1080, 2560×1440, and 3440×1440 viewports; DPR 1, 1.25, 1.5, and 2; grow/shrink; browser zoom; display-density changes; fullscreen enter/exit; and resize during a map fade. Include zero/invalid dimensions and oversized input values in pure metrics tests.

Check small maps, map edges, dense combat, attachments/animations, NPC body and quest-marker clicks, nameplates, damage values, and screen-centered effects. Check open, inactive, saved, dragged, expanded, and oversized windows; tooltip edges; long chat/quest strings; minimap mode changes; blank/disabled slots; and modal input capture. Test behavior, including positive and negative cases. Diagnostic images support manual inspection; they are not pixel baselines.

Run focused existing regressions and the new behavior tests for each slice, then a WASM build and live browser checks for the integrated change. Use the local toolchain first. `frontend/.agent/rules/build-flow.md` prohibits Docker builds unless explicitly requested; do not start Docker or services as part of a slice. Asset paths are read-only. `frontend/.agent/rules/project-structure.md` contains historical patch-workflow guidance; current Git tracks these source files. The original analysis changed only documentation and generated artifacts. Implementation and verification are now recorded in `progress.md`; the source-tracking workflow remains unchanged.

## Limits and deferred work

Original assets remain pixel art. The inspected character archive references about 391,000 bitmaps; the sampled monster frames are 35–37 pixels wide, and HUD number glyphs can be 7×9. Runtime scaling does not create additional detail. Do not regenerate assets, edit WZ/NX metadata/media, redesign all baked-in button artwork, add mobile/touch controls, or change gameplay/network units in these slices.

After live validation, Jacob chose to retain the original 800×600 Cash Shop composition, centered and proportionally scaled. This exception also applies to its MTS companion; gameplay keeps its responsive viewport and existing zoom policy.

Jacob's updated HUD reference places chat, a compact measured identity panel, stretchable gauges and the right action dock on one bottom row, without the full-width gray strip. The browser surface has a 1280×720 CSS minimum; smaller windows scroll instead of shrinking the controls further.

The current 8192×8192 RGBA atlas represents 256 MiB of raw texture storage, and draw indices are 16-bit. Larger visible scenes need batch-limit and GPU-memory checks. Higher DPR increases framebuffer work even when original sprite textures remain unchanged. Background quality may be rough in v1; player/monster visibility and correct input remain required.

Emscripten documents separate [canvas pixel sizing](https://emscripten.org/docs/api_reference/html5.h.html#c.emscripten_set_canvas_element_size) and CSS sizing. Existing FreeType supports [setting glyph pixel sizes](https://freetype.org/freetype2/docs/tutorial/step1.html#section-5). Keep the pinned toolchain in mind when choosing APIs; do not update dependencies for this work.
