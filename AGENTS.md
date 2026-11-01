# Game frontend guidance

In the Kitty workspace, explicitly read `../AGENTS.md` before work; a session
started at this Git root may not load the parent automatically. Read applicable
deeper instructions too. In a standalone checkout without the workspace file,
follow this guidance and use explicitly configured assets/services.

## Local essentials

- Complete the requested scope and preserve unrelated tracked/untracked work,
  validation, accessibility, security, error handling, and upstream licenses.
  Keep secrets/account data out of logs, captures, and reports. Do not commit,
  push, or deploy unless requested.
- Keep scratch material in one identifiable task directory; track disposable
  tool outputs and spawned processes and clean them up, including failed attempts.
  Preserve user files, required outputs, and minimal unresolved-failure evidence;
  report retained exceptions. No broad cleanup, shared-cache pruning, or stopping
  unrelated/active user processes. Browser/game caches are not disposable scratch;
  clearing them, resetting databases, or deleting volumes needs explicit authorization.
- Keep aggregate retained agent-managed disposable caches within 1 GB
  (1,000,000,000 bytes) across the workspace, not per repo/tool. Measure the
  preexisting baseline and before/after expensive work; ask before exceeding the
  budget with estimated peak/retention and cleanup plan. Toolchains, dependencies,
  required build outputs, and temporary peaks have separate costs; moving caches
  does not avoid the budget. Run expensive builds sequentially; inspect memory
  and reduce jobs under pressure. This is not a 1 GB RAM cap or a hard quota.

## Find and reuse the game's UI

- Before creating/replacing UI, search `src/client/IO/UITypes/`,
  `src/client/IO/Components/`, their callers, visible labels, related types, and
  `nl::nx` asset references. Inspect a comparable screen in the running client.
  Reuse/extend suitable implementations even when the user never mentioned them.
  Before adding another one, name the closest matches and explain the missing fit.
- Use game assets and established rendering/layout paths. `MapleButton` already
  maps normal, hover, pressed, and disabled artwork; `MapleFrame`, `Textfield`,
  `Slider`, `Icon`, and the shared tooltips cover common controls. `UINotice.cpp`
  uses `Basic.img` notice/button assets; `UIShop.cpp` uses `UIWindow2.img` shop art.
  Inspect metadata nodes, texture origins, hitboxes, fonts, spacing, and states
  before drawing anything new. Do not redraw available artwork or substitute
  generic HTML/CSS controls for in-game UI. If a required asset is genuinely
  missing, explain the search and ask before shipping a new style or placeholder.
- Floating panels/dialogs use `UIWindow`; docked HUD/full-screen scenes use
  `UIElement`. Preserve input routing, pointer capture, clamping, and user-moved
  positions. Follow `docs/ui-windows.md` and `docs/ui-layout-diagnostics.md`;
  update dimensions/hitboxes with artwork and inspect console layout warnings.
- The split asset set distinguishes `shared/UI.meta` from `shared/UI_83.meta`
  (classic Cash Shop artwork). Read `docs/testing.md` and `docs/cash-shop.md` and
  inspect current loaders rather than guess paths or regenerate assets.
- Inspect changed UI in the actual browser client: layout, text, clipping,
  hover/pressed/disabled/focus states as applicable, input, and relevant viewport
  sizes. Native tests, diagnostic images, and a WASM build supplement runtime
  checks; they do not prove visual correctness. Report runtime blockers honestly.

## Boundaries and existing guidance

- C++ client code is in `src/client/`; NX readers in `src/nlnx/`; LazyFS owns
  streamed assets and browser caching. `web/server.py` serves the page/build,
  `web/ws_proxy.py` bridges WebSocket to game TCP, and `web/assets_server.py`
  streams assets. Preserve v83 framing/connection behavior and cross-origin
  isolation headers. Python services do not own game logic.
- `src/` is tracked source in this fork. `.agent/rules/project-structure.md`
  describes an obsolete external patch workflow; do not untrack or remove source
  to follow it. Preserve license headers and vendored code notices.
- `.agent/rules/build-flow.md` requires explicit authorization for Docker builds.
  Use native checks first; Docker commands below are opt-in fallbacks, not
  permission to rebuild images or restart/reconfigure the running stack.
- Workspace integration lives in `../docker/frontend/` and `../docs/frontend.md`;
  it is optional for a standalone checkout. Keep asset roots, WZ sources, and
  preservation snapshots read-only; generate separate candidates and validate
  before an explicitly authorized promotion.

## Checks and build locations

From this repo root, in Bash with the native prerequisites from `docs/testing.md`:

```bash
./scripts/run_tests.sh --jobs 4
./scripts/run_tests.sh --jobs 4 -- -R '<affected-case>'
```

Asset suites additionally require `--assets` and an explicit absolute
`TEST_ASSET_DIR`; use `--sanitize` when relevant. Reuse `tests/support/` fixtures;
register new executables in `tests/CMakeLists.txt`. Native variants/reports live
under `build/tests/`; host and Docker CMake caches must remain separate.
For Python asset-service changes, with `web/requirements.txt` installed, run
`python -m unittest discover -s web -p 'test_*.py'` from this repo root.

Native WASM tooling uses `./scripts/build_wasm.sh --jobs 4` from this repo root
(Bash with Emscripten). Always pass the jobs flag: the script currently initializes
36 jobs despite its help text. Reuse compatible `build/` outputs.
When Docker builds are authorized, the Bash native-test fallback from this repo
is `../docker/frontend/scripts/docker_run_tests.sh --jobs 4`; the workspace-root
WASM command is `docker compose -f docker/frontend/compose.yml run --rm wasm-builder`.
The Compose builder is configured for four jobs, four CPUs, and 2 GiB RAM.
Do not overwrite incompatible host/container build state blindly. Run only checks
relevant to the task, skip builds for docs-only edits, and report executed checks
and skipped runtime/asset coverage accurately.
