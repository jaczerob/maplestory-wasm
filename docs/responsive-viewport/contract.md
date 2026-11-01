# Responsive viewport slice contract

Deliver a game that fills the browser viewport with readable crisp text, a visible HUD, and visible characters/monsters using existing pixel art. Background polish may be rough for v1. Do not implement beyond the root's assigned slice.

## Coordinate and rendering invariants

- Distinguish CSS viewport size, physical framebuffer size, UI logical size, and world logical size. One shared model computes the relationships. Root-owned slices 01 and 02 finalize its API; downstream agents consume the freshly supplied headers rather than inventing names.
- Keep `Constants::viewwidth()` / `viewheight()` in UI logical units for existing UI callers. Camera/background logic uses explicit world logical dimensions. World/map/physics/network values do not change. Use wide types for physical pixels; validate before narrowing logical values.
- Fill the viewport by extending/composing the view at the actual aspect ratio. Characters, icons, and controls retain their proportions. World zoom and UI size are independent; DPR changes density without independently changing apparent size.
- Jacob's shop exception: Cash Shop/MTS retain their centered authored 800×600 panels under the existing proportional UI scale. Their backdrop covers unused viewport space; their layout does not change gameplay metrics or zoom.
- The browser game surface stops shrinking at 1280×720 CSS pixels, as selected by Jacob. Smaller browser windows scroll over that surface; they do not reduce its readable scale. Canvas-rectangle input normalization must still work after scrolling.
- The bottom HUD follows chat → compact measured level/name/job panel → HP/MP/EXP gauges → SHOP/action dock. Gauge tracks fill to SHOP and retain native label proportions. HP/MP tracks keep at least their authored 137 logical units or the measured value width plus padding, whichever is larger; narrow chat before reducing that space. Remove the full-width gray strip.
- The small HUD action buttons share one group, size and row placement. Preserve a slot for the notice artwork. Remove the tiny chat scroll arrows and place the identity panel directly against the chat entry; chat artwork must end at its measured right edge without covering the identity panel. Keep chat open/close and transcript scrolling.
- The root calibrates numeric zoom/UI defaults, minimum desktop viewport, and framebuffer pixel budget in the foundation prototype. Illustrative 1080p scales are not approved defaults. No scale settings screen, mobile controls, or extra dependencies.
- Normalize native/browser pointer input exactly once. The existing local Emscripten build scales DOM mouse coordinates into canvas backing coordinates before GLFW callbacks. UI hit tests use UI logical coordinates; world/NPC/quest-marker hit tests use the corresponding world coordinates. Include the legacy VIEWYOFFSET exactly once. Double-click distance should stay meaningful in displayed units.
- Preserve a single frame clear, ordered world/UI draws, and a single final fade overlay. `flush` currently clears and replays the queued scene; calling it twice unmodified erases the first pass. Projection, CPU culling, clipping, and fill rectangles use the same logical space. Preserve lock/unlock map transitions and draw order.
- `Stage::draw` currently ends with `MapEffect::draw`, which contains screen-centered scene content. Route that content through the UI projection while leaving actor-attached effects and combat numbers in world space. Preserve timing/input-lock behavior.
- Rasterize font glyphs at sufficient density for supported output scales; preserve logical metrics, wrapping, alignment, textfield caret measurement, and clip bounds. The accepted implementation builds a stable 4x atlas once, preserving cached layouts and queued/locked glyph references across density changes. Text layout and rendering select the same base metrics across world/UI passes.
- Reuse shared transforms for actor/equipment/terrain consumers. Do not multiply each actor's positions/dimensions or alter collision shapes. Keep nearest-neighbor sampling for original sprite textures. Bitmap labels remain bitmap art until explicitly replaced by the assigned label slice.

## Change discipline and integration

- Follow SOLID, DRY, YAGNI, and KISS. Use existing UI hooks, drawing helpers, frame/gauge components, window clamping, and tests. Keep code readable; no framework rewrite, speculative options, unrelated refactoring, or new dependency.
- Allowed edit ranges identify focused candidates, not a prediction that every listed line must change. Read-only context is not permission to edit. If a missing dependency is essential, report its exact file/method and reason to the root before broadening the slice.
- Preserve public Text/Graphics/UI signatures where possible. The supplied compatibility inventory lists native test doubles for these APIs. If a signature truly changes, update every affected caller and double in the same shared-API slice; do not leave linkage failures for a later agent.
- Do not commit, push, switch branches, overwrite other agents' work, or change assets. The root owns integration and shared-file scheduling. `tests/CMakeLists.txt` is shared; return the required registration hunk for root integration if another slice owns it concurrently.
- Do not run Docker unless Jacob explicitly requests it. Do not start services, log in, or send messages outside this agent task. Use local focused tests and report toolchain limitations.
- Behavioral tests must include positive and negative cases. Do not add screenshot/pixel/change-detector baselines. Existing rendering stubs prove logical behavior only; a passing native suite is not proof of browser DPR or glyph quality.

## Handoff and completion

Before implementation, the root regenerates this packet against upstream slices and includes the current public interfaces. Confirm the recorded hashes and ranges are current. Read this packet and only its scoped sources; do not request the entire conversation or other slices.

Return the exact files changed, resulting public interfaces/caller changes, checks actually run and their results, unresolved behavior or visual checks, and any required follow-up. Do not claim a pass you did not run. End with what was not checked and the material remaining risk.
