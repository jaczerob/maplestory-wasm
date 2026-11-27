# Game frontend instructions

In the Kitty workspace, read `../AGENTS.md` and applicable deeper instructions. The workspace agreement covers local deployment, data safety, cleanup and resource limits. In a standalone checkout, use the commands below with explicitly configured services and assets. Preserve unrelated work. Commit or push only on request.

## Find and reuse the game's UI

- Before creating/replacing UI, search `src/client/IO/UITypes/`,
  `src/client/IO/Components/`, their callers, visible labels, related types, and
  `nl::nx` asset references. Inspect a comparable screen in the running client.
  Reuse/extend suitable implementations even when the user never mentioned them.
  Before adding another one, name the closest matches and explain the missing fit.
- For the unified HUD and game panels, reuse `UnifiedHudLayout`, `UIPanel` and the controls described in [Floating windows](docs/ui-windows.md). For the original entry screens and Cash Shop, inspect their NX artwork and existing controls. Preserve origins, hitboxes, pointer capture, clamping and focus. Check [layout diagnostics](docs/ui-layout-diagnostics.md) for geometry warnings.
- The split asset set distinguishes `shared/UI.meta` from `shared/UI_83.meta`
  (classic Cash Shop artwork). Read `docs/testing.md` and `docs/cash-shop.md` and
  inspect current loaders rather than guess paths or regenerate assets.
- Launch a fresh ChromeDriver session for the running client and quit it after checking layout, text, clipping,
  hover/pressed/disabled/focus states as applicable, input, and relevant viewport
  sizes. Native tests, diagnostic images, and a WASM build supplement runtime
  checks; they do not prove visual correctness. Report runtime blockers honestly.

## Boundaries and existing guidance

- C++ client code is in `src/client/`; NX readers in `src/nlnx/`; LazyFS owns
  streamed assets and browser caching. `web/server.py` serves the page/build,
  `web/ws_proxy.py` bridges WebSocket to game TCP, and `web/assets_server.py`
  streams assets. Preserve v83 framing/connection behavior and cross-origin
  isolation headers. Python services do not own game logic.
- Edit the tracked `src/` tree directly and preserve its upstream license notices.
- Use native checks first. Docker builds require explicit authorization under `.agent/rules/build-flow.md`.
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
