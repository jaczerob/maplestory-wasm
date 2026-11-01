# Responsive viewport coordination

Branch: `codex/responsive-viewport`. Root coordinates integration and personally reviews each Luna diff, its callers, and behavior tests before accepting a slice. Jacob accepted this work for v1 and requested a local commit on 2026-11-01; no push is requested.

| Slice | State | Review and verification |
| --- | --- | --- |
| 01 Surface | Accepted for integration | Root reviewed the corrected diff; native and canvas Node regressions pass. Full WASM build passes; live login resizes and mouse/keyboard input work. |
| 02 Render spaces | Accepted for integration | Root reviewed batching, lock/fade retention and pointer inversion; 11 combined native cases pass; renderer/Stage/Journey compile under Emscripten. |
| 03 Text density | Accepted for integration | Root reviewed glyph coverage/metrics, padding, fractional geometry, atlas row wrapping and cleanup; native tests and full WASM build pass. Live login text is legible at DPR 1. |
| 04 World | Accepted for integration | Root reviewed corrected interpolation, bounds, tiling and overlays; 5 camera cases pass; changed objects compile for WASM. |
| 05 UI lifecycle | Accepted for integration | Root reviewed shared modal centering/NPC footer layout and state preservation; 9 focused native cases pass. |
| 06 Edge HUD | Accepted for integration | Root corrected native strip heights/cover width and target hit regions; actual chat/buff and live input tests pass. Reserved-window interaction still needs runtime inspection. |
| 07 Status HUD | Accepted for integration | Root reviewed the reference row, measured identity, gauge labels/endcaps, numeric baselines and hit regions. Latest cleanup unifies icon sizing/spacing and removes the chat-arrow gutter; 20 focused button/HUD/chat/menu cases pass. |
| 08 Key labels | Accepted for integration | Root corrected label storage/fit; keyboard/editor/HUD regressions and actual Arial11 width checks pass for every supported key. |
| 09 Minimap and tooltips | Accepted for integration | Root reviewed actual frame/corner/origin bounds; 3 native cases pass including actual Text/Map/Skill texture coverage at all corners. Actual minimap interaction remains a visual check. |
| 10 Login | Accepted for integration | Root reviewed scenes/dialogs and first-press fixture; 2 actual layout cases and existing login/input cases pass; changed objects compile for WASM. |
| 11 Characters | Accepted for integration | Root reviewed actor/tag/slot/control origins and tiled scenery; two actual selection/creation tests pass, including paging and retained naming input. |
| 12 Shops | Accepted for integration | Root reviewed the restored authored 800×600 panel and shared card/hit geometry; focused tests pass. Remaining shop content issues are deferred at Jacob's request. |

## Local verification environment

Ubuntu 22.04 WSL now has the native compiler, CMake, Ninja, GLFW, FreeType and OpenGL development libraries. The existing build directory is Linux-root-owned, so local build commands run as that owner. Assets stay read-only at the workspace `assets` root; doctest is reused from the existing frontend test cache.

Emscripten 4.0.21 is installed in ignored `.cache/emsdk`. Native tests use its Clang 22 compiler in `build/tests/responsive-clang`; the first GCC11 build exposed an existing incomplete-template cache issue, so unrelated cache code was left unchanged. Isolated WASM configuration uses `build/responsive-wasm`. The complete Release build passed and its bundle is served locally from `build/`; the prior bundle is retained under `build/responsive-viewport/before-viewport` during runtime QA. No Docker images were built.

After the reboot, root recreated only `assets-server` with the existing image and current Compose mounts. Its old container used the obsolete `frontend/.cache/nx` mount and could not find the manifest. Current active assets are mounted read-only; no assets, databases or images were rebuilt.

## Temporary material and resources

Task-owned paths are `.cache/emsdk` (required pinned toolchain/dependencies), `build/tests/responsive-clang` (native verification), `build/responsive-wasm` (isolated WASM build) and `build/responsive-viewport` (scoped packets, inventories and small diagnostic probes). The task-created failed GCC directory `build/tests/responsive-native` was verified and removed after resuming. Preexisting test variants, doctest download and browser/runtime asset caches are not task-owned and remain intact.

After the chat-seam/minimum-gauge checks and object eviction, file payloads measure 702,011,872 bytes for the SDK cache, 140,866,815 for native verification, 15,768,075 for WASM verification and 9,753,545 for packets, captures and rollback. Counting all four conservatively gives 868,400,307 bytes, below the 1 GB disposable-cache budget. The complete required pinned SDK/dependency installation is separately 1,762,858,710 bytes including that cache; downloads are empty. Useful executables, reports, final bundles and rollback are retained outputs. Temporary probes, diagnostic images, symbol map and the served-JS diagnostic hook were removed. The latest cleanup removed 72 native object files totaling 38,105,800 bytes plus the generated symbol map and resolved-failure report. No temporary agent processes remain. Native and WASM builds ran sequentially with two jobs; linking also limited Emscripten/Binaryen task-local workers. Latest WSL available RAM was about 13 GB with no swap use. No global limits or system settings changed.

## Prototype sizing policy

For positive validated CSS dimensions, world scale is `min(2, width/800, height/600)` and UI scale is `min(1.5, width/800, height/600)`. Density is capped at 2 and an initial 8,294,400 framebuffer-pixel budget. Logical sizes and actual framebuffer ratios govern pointer inversion. These starting values still need live-browser calibration.

## Acceptance record

01 review fixes: restore final CSS sizing after Emscripten resizes the canvas; invert actual CSS/framebuffer/logical dimensions; clamp pointer extremes before rounding; refresh the pointer before button routing after a stationary resize. Root reran the Node canvas harness and native viewport/window tests. Full WASM linking and live login rendering passed; playable-world scale calibration remains open.

The integrated native run passes 79 cases (33 unit, 46 asset cases), including real FreeType glyphs/label widths, actual character/tooltip/dialog composition, HUD/menu geometry, retained input, NPC conversation state and existing packet/asset regressions. Report: `build/tests/responsive-clang/reports/responsive-junit.xml`. After that run, root evicted 99,119,208 bytes of task-owned object cache and 11 disposable diagnostic images, preserving executables, libraries, configuration and reports. The full WASM build uses the existing muted Settings, two compiler jobs, `EMCC_CORES=2` and `BINARYEN_CORES=2`.

The complete WASM Release build passed with Emscripten 4.0.21. `node --check` passed for the generated JavaScript, and the local server returned the new 6,089,669-byte WASM bundle. Optional include-what-you-use checks were unavailable. No unrelated full native suite was run.

The packets and all four inventories were regenerated after integration. Current scoped context is 78 production edit candidates, 18,779 full-file physical LOC and 9,967 unique edit-focus LOC across 232 inventoried files. These counts describe handoff context, not the final diff. No commit or push was made.

## Live browser verification

The earlier native Firefox inspection stopped because browser URL policy enforcement was unsupported. No screenshot/input came from that path. The resumed run selected the supported in-app browser and its responsive viewport capability for runtime QA. Jacob agreed to enter the local test session manually once the reviewed build is ready. The existing Firefox window is not controlled.

At DPR 1, settled login layouts were inspected at 1366×768, 1920×1080, 2560×1440 and 3440×1440. The canvas fills each viewport, the authored group stays centered and proportional, and input text is legible. Clicking the account field and entering/clearing `view` with real key events worked at the restored 1280×720 viewport. The automation text-insertion API does not supply the canvas keyboard events; key presses do. No console errors or warnings were returned by the final focused check. Screenshots are retained in `build/responsive-viewport/login-*.png`.

The viewport override was reset and the page shown to Jacob for manual login. Live HUD/world, minimap/tooltips, shops, character screens, map fades, fullscreen, browser zoom and physical high-DPR display checks remain pending. Native/Node density tests do not replace those visual checks.

## Chrome HUD follow-up

Jacob authorized control of his existing Chrome game session and reported poor HUD appearance. The 2560×1169 DPR-1 capture (`build/responsive-viewport/hud-before.jpg`) exposed unused slot grids from stretching the entire 1366-pixel background, gauge values below their tracks, clipped EXP and excessive chat width. The earlier tests checked on-screen bounds and strings but missed those composition failures.

A scoped Luna review verified the actual asset metadata. Root assigned a second Luna the small `Texture::draw_region` extension, reviewed its UV/validation path and corrected natural crop placement for nonzero source origins plus line endings. Root integrated sampling only the first 800 background pixels, measured text baseline placement, key-label line-box fit and authored 502-unit chat width. Original art stays read-only. Eight focused native cases pass (`reports/hud-crop-junit.xml`), including positive/negative source-region behavior, linked texture origins, numeric baselines and editor cell fit. The rebuilt browser bundle still requires live acceptance.

The first HUD correction's full WASM build and generated JavaScript syntax check passed (6,091,360-byte WASM). Jacob authorized direct login for local validation. Chrome inspection confirmed that intermediate HUD at 1366×768, 1920×1080, 2560×1169, 2560×1440 and 3440×1440, including open/closed quickslots and the inventory button. Complete ultrawide proof uses `screenshot({fullPage:true})`; default captures can crop emulated viewports to the physical browser area. Intermediate proof images were later removed in favor of the final reference layout. Equipment hover did not display a tooltip in this session; live tooltip acceptance remains open. Browser shortcut input did not establish a high-DPR test, so only DPR 1 is visually verified.

Cash Shop entry/exit worked, but its stretched background and independently moved content failed visual composition. Jacob then explicitly chose to keep Cash Shop as its original 800×600 panel, centered and scaled proportionally, while gameplay stays responsive. Root stopped the proposed panel recomposition and assigned Luna the smaller authored-layout restoration for Cash Shop/MTS; root review, focused tests and browser acceptance follow. This replaces the original12 responsive-grid plan.

Jacob then supplied a HUD reference and chose a 1280×720 minimum game viewport. Root owns the browser minimum/overflow behavior and its Node harness; Luna owns the bottom-row composition: chat, compact measured identity, HP/MP/EXP stretching to SHOP, and the right dock. The full-width gray strip is removed. Root review caught and returned corrections for repeated dock-position stability, minimum readable gauge widths, bottom-aligned chat entry and long identity labels before integration. Shared world metrics and the shop's authored layout stay unchanged.

Before reloading, live Chrome checks passed for NPC body selection, dialogue text/footer interaction, retained dialogue during shrink to 1366×768, minimap NPC-list expansion and right-edge clamping of the expanded window. The minimap position/mode and viewport override were restored. A preexisting initial minimap frame emitted zero-dimension layout diagnostics; the settled minimap looked correct. Shops, combat, map fades, fullscreen and actual high-DPR checks remain open.

## Final reference HUD and input validation

The first reference HUD used measured level/name/job widths, preserved native panel endcaps and gauge labels, stretched HP/MP/EXP to the SHOP edge, and reserved a measured gutter for chat's two small resize controls. Chat entry ended at the viewport bottom and the full-width gray strip was removed. Root reviewed Luna's changes and corrected dock stability, cropping origins, text baselines, ellipsis measurement and gutter arithmetic. Twenty focused HUD/chat/menu/shop native cases passed in `reports/reference-hud-junit.xml`. The later cleanup below removes those arrows and their gutter.

The browser canvas has a 1280×720 CSS minimum. The Node harness passes readiness, density/pixel budget, usable client dimensions, minimum/zero dimensions and deferred resize/coalescing cases. Browser resize events only queue metrics; the normal game loop applies the latest size. This avoids calling C++ while an Asyncify asset read is suspended.

Shop paging plus immediate resizing exposed a second input entry problem: a GLFW callback could load new NX artwork outside the normal loop. Luna implemented a small ordered input queue; root reviewed the callbacks and corrected close-state handling so the client cannot exit before the queued close is dispatched. Native input remains immediate. Browser callbacks capture pointer position and event time, and dispatch from the game loop. The queue removes each event before calling it. Nine focused native viewport/input cases pass, including deferred FIFO dispatch, events arriving during dispatch and interrupted dispatch without replay (`reports/input-viewport-junit.xml`).

The final full WASM build and generated JavaScript syntax check pass. The served WASM is 6,102,430 bytes. Chrome passed final login/channel/character entry, chat text retained across resize, quickslot open/close, action-menu inventory selection, and return from Cash Shop. The reference row was inspected at 1280×720, 1920×1080, 2560×1169 and 3440×1440, all at DPR 1. At a 1000×600 browser size the canvas/backing remain 1280×720; vertical page scrolling reaches the HUD and chat clicks/type/clear still agree after scrolling. Mouse-wheel events over the canvas are consumed by the game; horizontal overflow interaction was not verified through automation.

Cash Shop preserves its centered authored 800×600 composition. The exact page-1 NEXT click followed by shrink to 1280×720 now reaches page 2 once, remains responsive and emits no new runtime failure. EXIT returns to the responsive game/HUD. Entry/exit fades were observed, but resize during a map-transition fade was not tested. Placeholder/missing shop artwork and names remain outside this slice at Jacob's request. These were not compared with the old bundle, so do not classify them as confirmed preexisting behavior. No transactions were tested. MTS has native composition coverage; its live browser layout remains unchecked.

Final proof is `build/responsive-viewport/hud-reference-{1280,1920,current,ultrawide}.jpg`; the complete ultrawide image and smaller HUD crops retain game context. Chrome's temporary viewport override was reset and scroll offsets returned to zero. Only DPR 1 has visual acceptance. Physical high-DPR/zoom/fullscreen, live equipment-tooltip appearance, dense combat and broader map/character-creation states remain unchecked. The current intro-map minimap still emits zero-dimension layout diagnostics; the earlier settled forest minimap interaction passed.

The twelve slice packets and four inventories were regenerated and checked after the final source changes. `git diff --check` passes. No assets, protocol, backend source, databases or shared caches were changed; no commit or push was made.

## HUD control cleanup

Jacob requested equal size/spacing for the two left icon buttons, one shared button group, removal of the small chat arrows and closure of the chat-to-identity gap. Read-only metadata inspection measured Chat/Claim at 23×21 versus the existing 34×21 action artwork. The eight interactive icons now use one `ICON_BUTTONS` definition, a shared 34×21 logical size and uniform placement. The existing notice sprite keeps its own 34×21 row slot between Claim and Character. `MapleButton` gains a size-aware constructor; existing constructors retain native sizing. Drawn geometry and hitboxes agree for normal, hover, pressed and disabled states.

Luna removed the unused scrollUp/scrollDown controls, enum entries and `right_padding()` API. Root reviewed the removal and tests, removed the status consumer/test stub, and placed the identity panel exactly at the chat edge. Chat open/close, its transcript slider and drag resizing remain in place. A live intermediate inspection caught the wider buttons covering the notice artwork; root corrected its slot and added it to the equal-size/spacing regression.

All 20 focused button/HUD/chat/menu native cases pass in `reports/hud-controls-junit.xml`. Coverage includes all button visual states, invalid-size fallback, inactive drawing, equal row dimensions and adjacent placement across viewports, notice visibility, matching button hitboxes, removed arrow art/hit targets and exact chat/identity adjacency. The final WASM build and generated JavaScript syntax check pass; the locally served WASM is 6,097,700 bytes.

The first final browser pass timed out while reloading Chrome; a temporary in-app preview and desktop fallback also timed out. No desktop app input was performed. On 2026-11-01, root recovered the existing Chrome tab, reloaded it and entered the local test character. The final cleanup passed live inspection at 2560×1169 and 1280×720, both at DPR 1: all nine icon-row slots have equal size/spacing, the notice remains visible, the chat arrows are absent and the identity panel touches chat. Chat close/reopen and the inventory button work. An unsent `view` draft survived resizing back to the normal viewport and was then cleared without sending. The inventory was closed and the viewport override was reset.

Final cleanup proof is `build/responsive-viewport/hud-controls-current.jpg` and `hud-controls-1280.jpg`. Earlier `hud-reference-*.jpg` files show the prior reference HUD. The temporary in-app preview was explicitly closed and its empty tab list verified; the user's Chrome game tab remains open. Physical high-DPR, zoom/fullscreen, combat and live equipment-tooltip appearance remain unchecked. The intro-map minimap still emits the previously recorded zero-dimension layout diagnostics. No active user browser tab or unrelated process was closed.

## Chat seam and minimum gauge widths

Jacob then reported clipping at the chat/identity seam. A new regression reproduced chat strips extending three logical units beyond their measured right edge and the transcript top artwork extending ten units. The strips now draw to the measured chat width, accounting for texture origins; the transcript top also ends at that edge. Open/closed chat artwork stays within its right boundary at widths 140, 300 and 502, preserving the adjacent level-panel border.

Jacob also requested minimum HP/MP lengths with chat narrowing first. Both tracks now reserve at least their authored 137 logical units or measured value width plus six units, whichever is larger. The existing layout calculation gives chat the remaining space. Nine focused chat/HUD cases pass, including small and 32767 HP/MP values across logical widths 853, 1067 and 1707; report: `reports/chat-seam-gauges-junit.xml`. The full-name value fixture uses the supported narrow layout rather than legacy 800-unit composition, where the larger gauge minimum can require name ellipsis.

The full WASM build and generated JavaScript syntax check pass. The locally served WASM is 6,097,826 bytes and the served-directory JavaScript matches the built hash. Packets/inventories were regenerated and verified; `git diff --check` passes. Chrome reload/inspection commands timed out during the automated final visual check, so no new browser acceptance capture is claimed for this follow-up. Jacob subsequently reported that everything looks good, providing visual acceptance. Prior HUD captures precede this seam/minimum-width follow-up.

No known blocker remains for this HUD slice. Broader outstanding validation is physical high-DPR, browser zoom/fullscreen, live equipment tooltips, dense combat, resize during map fades and the live MTS layout. Missing Cash Shop content remains deferred; intro-map background/minimap issues remain. Large HP/MP values have native coverage, not a live high-stat character check. Jacob accepted these remaining limits for v1 and requested a local commit. No push is requested.
