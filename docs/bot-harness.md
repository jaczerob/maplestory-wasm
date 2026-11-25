# Headless bot harness

`kitty-bot` is an opt-in native C++ executable for testing a local Kitty server. It uses the client's v83 session, packet handlers, map loading, game updates, and key routing. One process owns one character session. The runner reads commands from stdin, writes JSON responses to stdout, and writes diagnostics to stderr.

## Implementation slices

| Slice | Owned code | Contract |
| --- | --- | --- |
| Platform and assets | `src/client/Bot/{Platform.cpp,Assets.cpp}` and native NX loader paths | Replace the window, OpenGL drawing, and audio boundaries. Retain texture geometry, usable text layout, and the deferred map transition callback. Bind the existing native NX reader to an explicit read-only asset root. |
| Client runtime | `src/client/Bot/Runtime.cpp`, login handlers, and stage readiness | Start the existing C++ subsystems, drive login with the normal packets and handlers, and tick gameplay at the client timestep. Route keys through `UI::send_key` and report connection, phase, map ID, and position. |
| Agent interface | `src/client/Bot/Main.cpp` and CLI regression checks | Read a finite line-oriented command language and keep the client ticking while waiting for commands or game state. Release held keys on completion. Emit JSON and keep credentials out of output. |
| Build and integration | `src/client/CMakeLists.txt`, `src/client/Bot/Runtime.h`, and native socket integration | Build a separate target without browser translation units. Reuse the native TCP transport with bounded connect and handshake. Review the slices together and run terminal checks with the local backend. |

The platform slice supplies the existing `Window`, `GraphicsGL`, `Sound`, and `Music` interfaces and loads archives through `nl::nx`. The CLI and runtime share `Bot/Runtime.h`. A map becomes ready only after the server's field transition has loaded and spawned the player. The runtime preserves the transition's ordering without drawing a fade.

## Build and run

Use Linux or WSL with CMake, Ninja, Clang, and the Asio, GLFW, OpenGL, and FreeType development headers (`libasio-dev`, `libglfw3-dev`, `libgl-dev`, and `libfreetype-dev` on Ubuntu). Run from the frontend repo. The executable uses the fonts in this checkout.

```bash
CXX=clang++ cmake -S src/client -B build/headless-bot -G Ninja \
  -DJOURNEY_BUILD_BOT=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/headless-bot --parallel 3
build/headless-bot/kitty-bot --check-assets /absolute/path/to/assets
```

Start the local Kitty game services. Export `KITTY_BOT_ACCOUNT` and `KITTY_BOT_PASSWORD` for a dedicated existing test character. Run `kitty-bot` with that character name and the absolute asset root. The process user needs read access to the split `shared/` and `client/` folders. `--host`, `--port`, `--world`, and `--channel` default to `127.0.0.1`, `8484`, `0`, and `1`. The account must have PIC disabled, as configured in the local stack.

The bot needs direct access to both the login and advertised channel ports. For a Linux container on Docker Desktop with the Kitty stack published on the Windows host, use `--host host.docker.internal`. WSL in NAT mode has its own loopback address.

```bash
build/headless-bot/kitty-bot --assets /absolute/path/to/assets --character SmokeTester
```

An agent can send the following commands to the running process or pipe them in as a script.

```text
wait map-ready 10000
state
hold ArrowRight 250
state
quit
```

`press KEY` applies the key for at least one game tick. `hold KEY MS` releases it when the hold completes. Use `wait map ID [MS]` after interacting with a portal to assert a specific destination. Every nonblank command returns a JSON result with `ok`, `phase`, `connected`, `map_ready`, `map_id`, `x`, `y`, `tick`, and `login_error`. A failed command adds an `error` string. Invalid startup options exit with code 2. Startup failures exit with code 1.

## Checks

Run the CLI behavior checks with Node.js and the fixture target. These checks cover command parsing, movement key release, idle ticking, destination-map waits, timeouts, and shutdown.

```bash
cmake --build build/headless-bot --target kitty-bot-cli-fixture --parallel 3
node tests/bot_cli_test.js build/headless-bot/kitty-bot-cli-fixture
```

For a live smoke test, wait for the first map to load, hold a movement key, and verify that the position changes. Enter a known portal and verify that the destination map loads. Refused connections and unanswered handshakes produce bounded startup failures.

## Maple Island scenarios

`scripts/maple-island-qa.mjs` launches all configured characters concurrently. It uses `inspect` to read gameplay state and `act` for specific operations such as selecting a loaded NPC, choosing a dialogue option, picking an item from the current shop, or accepting a pending invitation. Movement, jumps, climbing, attacks, and pickups use client key input. Use `hold ArrowRight+Alt 210` to send a two-key action.

Run the suite with a local profile file and the executable and asset paths in the environment.

```bash
KITTY_BOT="$PWD/build/headless-bot/kitty-bot" KITTY_ASSETS=/absolute/path/to/assets \
  node scripts/maple-island-qa.mjs /private/profiles.json - /absolute/path/to/report.json
```

The profile file maps `explorer`, `hunter`, `merchant`, and `partner` to objects with `account`, `password`, `character`, `map`, and `cid`. The optional `channel` defaults to 1. Set `merchant` on the merchant profile to the shop NPC ID. Keep this file local. Optional `trail` and `reviver` profiles add Southperry travel and death/revival. The explorer starts on map 10000. Give the hunter a starter weapon, a potion, and available points. Start the merchant and partner together near the same shop. The trail starts on 1010000, and the reviver starts low on health in a hunting field.

Pass `-` for live portal discovery. To supplement it with authored data, supply a catalogue with `fields` keyed by map ID and `quests` containing `ID`, `Start`, `Complete`, and `EndAct` endpoint data. The runner records a redacted JSON report with passed, failed, and blocked cases. Start fresh fixture characters for a full replay because quests, positions, equipment, and funds change during the suite.

Set `MAPLE_ISLAND_QA_ONLY` to a comma-separated list of scenarios for a targeted replay. `market` uses the merchant alone, `forfeit` uses the explorer with an active side quest, and `skill-cast` uses the hunter after learning Three Snails. Optional `reactor`, `departure`, and `deck` profiles start on maps 1000000, 2000000, and 1020000 respectively. The reactor profile needs a starter weapon and item 1042003 for the legacy quest check. The departure profile needs level 7 or higher and at least 150 mesos to exercise the fare dialogue.

The remaining coverage uses the same runner and profile file.

- Give two profiles the names `xpAttacker` and `xpObserver` for `party-xp`. Start them in the same hunting field and channel with enough HP to survive. Give the attacker a weapon. The observer keeps still through both kills.
- Give two profiles the names `tradeSeller` and `tradeBuyer` for `trade`. Start them together and give the seller exactly one copy of the item specified by `tradeItem`. Give the buyer at least 100 mesos and zero copies. The suite declines an invite, cancels a trade, and trades that item for 100 mesos. Then select `trade-settlement` with the same characters and expected post-trade `tradeBalance` values to verify their inventories and wallets on reconnect.
- For a quest profile, use any unused role name, set `scenario` to `quests`, and supply `checks` such as `[[1041, 12100, "start"], [1042, 12100, "unavailable"]]`. Each check names the quest, NPC and expected state. The catalogue needs `questNames` keyed by quest ID to match menu labels. The optional fourth element can declare `kills` before travel, a destination `field` or array of fields, and zero-based dialogue `answers`.
- For a side-field profile, set `scenario` to `fields` and list consecutive destination IDs in `portals`. Mai's four training routes need fixtures with the corresponding quests active. Use `scenario: "training-gate"` for a fixture that has no active training quest.
