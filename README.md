# Kitty browser game client

This fork compiles the MapleStory v83 C++ client to WebAssembly. `src/client/` owns gameplay, rendering, input and networking. `src/nlnx/` reads NX data. LazyFS streams asset ranges into a browser cache. The two Python services serve the page and the asset bundle.

The client speaks only `kitty.game.v1` over browser WebSockets. Native (non-WASM) builds are the [unit tests](docs/testing.md) only; they have no network start and do not play.

## Build and run on the host

Run from this repository root. Install Emscripten with `emcmake` and `emmake` on PATH, CMake, Make, Bash and Python with pip. Use a compatible host build directory. The workspace container builder also uses `build/`.

```bash
./scripts/build_wasm.sh --jobs 4
python -m pip install -r web/requirements.txt
```

The build writes `build/JourneyClient.js` and `build/JourneyClient.wasm`. The client signs in through the same-origin account API and opens `/game/login` and `/game/channel/{n}`; serve it behind the [typed gateway](../docker/frontend/typed.md). There is no game TCP destination to configure.

To serve the page and assets yourself, supply a compatible asset root containing `manifest.json`, `shared/` and `client/`. From this repo root, run each service in a separate terminal.

```bash
python web/server.py
python web/assets_server.py --port 8765 --directory /absolute/path/to/assets
```

The page is at `http://localhost:8000/web/`. Set the asset endpoint in [web/config.json](web/config.json) for your environment. Game routes are same-origin, so sign-in needs the typed gateway in front of both. With the complete Kitty workspace, use the [Docker runbook](../docker/README.md) for the workspace-specific ports and mounts.

## Development guides

- [Tests](docs/testing.md) covers native suites, asset checks, WebGL and ChromeDriver validation.
- [Floating windows and panels](docs/ui-windows.md), [layout diagnostics](docs/ui-layout-diagnostics.md) and [responsive UI](docs/mobile-ui/README.md) cover client UI ownership.
- [Cash Shop](docs/cash-shop.md) documents the shop flow and asset coverage. [Game protocol](docs/game-protocol.md) and the [protocol library](protocol/README.md) describe the `kitty.game.v1` session.
- [Upstream client history](src/client/README.md) records the JourneyClient and LibreMaple lineage.

## Auto-battle

Enter `/autobattle` or `/ab` in chat to toggle auto-battle on the current map.
The client cycles through distinct skills on the configured quick slots, skips unavailable
skills, and falls back to a legal basic attack. Existing buffs, summons, and toggles
are not recast while active. Quick-slot binding changes take effect immediately.

System menu → Game Options controls BGM/SFX volume and mute plus HP/MP warning
percentages. Changes apply immediately; OK saves them to the account and Cancel
or Escape restores the values from when the panel opened. Tab selects a control;
arrows adjust percentages and Space toggles mute. Settings load again when
entering a channel.

While auto-battle is active, HP/MP warnings trigger recovery from the configured
quick slots (default 50%; 0 disables that resource's recovery). A usable Heal
or beginner Recovery spell takes priority over HP potions; HP and MP potions
use their asset-defined flat or percentage recovery. Empty stacks and unrelated
items are skipped. Recovery waits for stat/inventory feedback before another
request, with a three-second retry timeout if feedback is missing.

Manual movement, jumping, or attacking disables auto-battle. Chat and other UI
remain available. Switching away from the game pauses automation; death, map or
channel changes, and disconnects clear it. The browser must remain in the foreground.

Navigation uses ordinary walking, jumping, dropping, ropes, and ladders. Swimming,
flying, and movement-skill routes are outside this version. Takeoff sampling can miss
narrow jump windows; unreachable or stalled targets are skipped. Skill execution and
server validation use the existing gameplay protocol.

## Attribution and license

This project is for **educational and preservation purposes only**.

- **MapleStory** is a trademark of **NEXON Korea Corporation**.
- All game assets, art, music, and related content are copyright of their respective owners.
- This project does not distribute any copyrighted game assets.
- Users must provide their own legal copies of game assets (`.nx` or `.wz` files).
- This project is not affiliated with, endorsed by, or connected to NEXON in any way.


Client code is distributed under the [GNU Affero General Public License v3.0](LICENSE).
