# Client tests

The native tests use CMake, CTest and doctest. They exercise client code without
starting a browser, GPU context, web services or Cosmic. No live-server tests are
included. The WASM build remains a separate check because native tests cannot
validate Emscripten, WebGL or LazyFS browser behavior.

## Run locally

The default suite needs CMake 3.21+, a native C++17 compiler (Clang or GCC), and
a build tool such as Make. The first configure downloads doctest 2.4.11 and
verifies its SHA-256; subsequent runs reuse the dependency and compiled objects.
`CC` and `CXX` can select the compiler when configuring a new build directory.

```bash
./scripts/run_tests.sh
./scripts/run_tests.sh -- --output-on-failure -R packet
./scripts/run_tests.sh -- -N                    # List individual cases
./scripts/run_tests.sh --release               # Assertions stay enabled
./scripts/run_tests.sh --sanitize              # Address + undefined behavior checks
./scripts/run_tests.sh --jobs 4
```

Everything after `--` is passed to CTest. A failing test, failed build, or filter
matching no tests returns a nonzero status. Listing with `-N` does not run tests.
The runner sets UBSan to stop on the first error by default; `UBSAN_OPTIONS` can
override its diagnostics for investigation.

Some Apple Clang/OS combinations can stall inside ASan initialization before
test discovery. Use the Docker sanitizer command below, or select an installed
LLVM compiler with `CC`/`CXX` for a fresh sanitizer build directory.

## Browser validation with ChromeDriver

Use a compatible Chrome and ChromeDriver with Selenium. Launch a new session for the task with an isolated profile. ChromeDriver starts Chrome itself. Point the session at the deployed page, exercise the actual flow and inspect the rendered state. Always quit the driver. The agent locates a compatible driver or uses Selenium Manager to resolve it. With Python Selenium 4 installed, run the following against the local game deployment. An explicitly provisioned driver can also be passed via `Service(executable_path=...)`.

```python
from selenium import webdriver

options = webdriver.ChromeOptions()
options.add_argument("--headless=new")
with webdriver.Chrome(options=options) as driver:
    driver.get("http://localhost:8000/web/")
    assert driver.find_element("id", "canvas").tag_name == "canvas"
```

This smoke check establishes that the page contains the game canvas. For UI changes, exercise the affected screen and verify focus, pointer input, viewport changes and relevant rejection paths. For touch and software-keyboard changes, distinguish desktop emulation from checks on a physical device.

## Browser graphics checks

With the existing local web server running, prepare the asset-free GPU checks:

```sh
node scripts/prepare_graphics_webgl_test.mjs
```

Navigate the ChromeDriver session to [the shader checks](http://localhost:8000/build/tests/graphics-webgl/graphics_webgl_test.html). The page compiles the current production shaders in WebGL 1 and 2,
then checks integer and fractional scaling, DPR, flips, cropped atlas regions,
transparent edges, blending, solid fills, and the existing font path. Both
contexts must pass, followed by `PASS: all production shader checks`. These checks do not
replace a WASM build or visual checks in the running game.

## Editor setup (clangd)

Run `./scripts/run_tests.sh` once to download doctest and generate the native
compile commands. `tests/.clangd` reads them from
`build/tests/clangd/compile_commands.json`, so test files use the native compiler
and doctest include paths instead of inheriting the WASM client's configuration.

The runner refreshes this database after each successful local configuration,
including Release and sanitizer builds. Run `./scripts/run_tests.sh --assets`
when editing asset tests so their graphics dependencies are included. The editor
database follows the latest local configuration; Docker runs leave it unchanged
because their compiler and dependency paths refer to the container filesystem.
A host configuration is needed for host clangd even when tests run in Docker.

If VS Code still shows stale missing-header or `TEST_CASE` errors after running
the tests, run **clangd: Restart language server** from the Command Palette.

## Tests using NX assets

```bash
export TEST_ASSET_DIR=/absolute/path/to/assets
./scripts/run_tests.sh --assets                 # Unit and asset suites
./scripts/run_tests.sh --assets -- -L assets    # Only asset cases
./scripts/run_tests.sh --assets -- -R npc       # NPC regressions
```

Native tests require GLFW (`libglfw3-dev` on Ubuntu or `brew install glfw` on macOS).
Asset tests also need FreeType headers/library and native OpenGL headers. On
macOS, the Xcode command-line tools supply OpenGL and `brew install freetype`
supplies FreeType. On Ubuntu, install `libfreetype-dev libgl-dev`.

The asset suite reads metadata from the full asset root. It requires
`shared/Character.meta`, `Etc.meta`, `Item.meta`, `Map.meta`, `Mob.meta`, `Npc.meta`,
`Quest.meta`, `Reactor.meta`, `Skill.meta`, `String.meta`, `UI.meta`, and `UI_83.meta`.
`UI.meta` is the client's newer UI
set; `UI_83.meta` supplies the classic Cash Shop artwork. Configuration fails
with the missing path when an explicitly enabled asset suite lacks a required
file.
These are compatibility tests against the local asset set, so a different set
can produce legitimate differences. The default suite never opens these files.

All NX data is read-only. Tests create diagnostic images and text files in their
build directories, never under `assets/`.

## Docker fallback

In the full Kitty workspace, use the following Bash commands when the native toolchain or optional asset dependencies are unavailable. Set `TEST_ASSET_DIR` to the absolute asset root for asset tests.

```bash
../docker/frontend/scripts/docker_run_tests.sh --jobs 4
../docker/frontend/scripts/docker_run_tests.sh --assets --jobs 4
../docker/frontend/scripts/docker_run_tests.sh --sanitize --jobs 4
```

The fallback accepts the same arguments and `TEST_ASSET_DIR`. Its image includes
the verified doctest dependency. Image creation needs internet access; test
execution uses `--network none`. The explicit asset root is mounted read-only. It starts
no web services and uses no shared game-server network.

## Build directories and reports

Host builds live in `build/tests/native-Debug/`, with `-assets` and `-sanitized`
suffixes as requested; `--release` selects `native-Release`. Docker prefixes its
directories with `docker-` so compiler caches are never shared with the host.

Each build directory contains:

- `reports/junit.xml`: the CTest result, suitable for CI ingestion.
- `Testing/Temporary/LastTest.log`: complete test output, including failures.
- `work/<executable>/artifacts/`: PPM previews, TSV text placement, and raw BGRA
  reward artwork from the existing drawing regressions. These are diagnostic
  captures, not pixel-comparison baselines.

JUnit from a previous run is removed before configuration, so a failed build
cannot leave an old successful report behind. Tests run with a 120-second
timeout and are individually discoverable. Cases execute in separate processes
to isolate the client's existing singletons and metadata caches.

The `native-tests` GitHub Actions workflow runs the self-contained suite on Linux,
on macOS in Release, and on Linux with sanitizers. It uploads reports and failure
logs even after a test failure. Assets are not distributed in Git, so asset tests
remain an explicit local/Docker check. The existing WASM build workflow remains
enabled alongside native tests.

## Add a test

Write named `TEST_CASE`s in `tests/<feature>_test.cpp`, using doctest `CHECK`,
`REQUIRE`, `CHECK_THROWS_AS`, `SUBCASE`, and `CAPTURE` as appropriate. Use `REQUIRE`
for preconditions before indexing a container; use `CHECK` for independent
expectations. Do not use runtime `assert`, which can disappear in Release.

Register a new executable in `tests/CMakeLists.txt`:

```cmake
client_test(example_test unit)
# Inside the TEST_ASSETS block:
client_test(example_assets_test assets test_asset_client test_asset_support)
```

Cases added to an existing executable are discovered automatically. Add production
sources to the shared `test_core` or `test_asset_client` target when necessary;
they compile once per build variant. Keep separate executables for scenarios
whose legacy boundary stubs define conflicting production symbols.

Reusable support lives in `tests/support/`:

- `typed_login_double.h`: records the entry screens' `TypedLogin` commands and answers
  creation queries.
- `assets.h`: explicit NX paths, scoped root binding, and artifact paths. Files
  stay open for the process lifetime because production metadata caches hold nodes.
- `inventory_stub.h`: controlled inventory contents for quest scenarios, reset
  between cases. Inventory behavior itself is tested with the production class.
- `hud_doubles.h`: graphics, NX data, and UI-singleton doubles for asset-free HUD
  tests. They record generated-texture draws, text, sent actions, and quickslot
  bindings; `HudFixture` resets them between cases.
- `render_capture.h`: captured bitmap draws and a shared PPM compositor supporting
  scaling, mirroring and opacity.
- `texture_capture.cpp`: a shared boundary stub for character/equipment composition
  tests. NPC button tests separately link production `Texture.cpp`.

Use client-observable results. Seams send `kitty.game.v1` commands through `TypedField` or
`TypedLogin`; tests double those (see `support/typed_login_double.cpp`) and check the
envelopes or recorded commands, not wire bytes. Control time through existing
client inputs (for example `Questlog::set_server_time`), not sleeps. Restore any
global state when adding cases to an executable that can also be run directly.
Do not add server provisioning, account creation, or database resets.

The per-feature `scripts/test_*.sh` launchers were replaced by this runner. The
obsolete status-bar test remains removed.
