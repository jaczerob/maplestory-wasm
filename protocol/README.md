# Direct gameplay session

The [release manifest](release/manifest.json) pins the backend's gameplay 1.0 descriptor and Go/Rust fixture bytes. The C++ session uses the [generated wire types](generated/game.pb.h) and a vendored nanopb 0.4.9.3 C runtime. Building consumes checked-in sources and requires a C11/C++17 compiler and CMake. Generator tools and the backend repository are needed only when updating the contract.

## Build and test

From the frontend checkout, using a fresh native build directory:

```sh
cmake -S protocol -B build/game-protocol -DCMAKE_BUILD_TYPE=Release
cmake --build build/game-protocol --parallel 2
ctest --test-dir build/game-protocol --output-on-failure
```

The regular native test suite also registers `unit.direct_session`. For interop and regeneration checks, install `nanopb==0.4.9.3` and `protobuf==7.35.1` into a private Python environment. Run the same program with your build platform's executable suffix/path.

```sh
python protocol/generate.py --check
python tests/game_codec_fixtures.py build/game-protocol/direct_session_test
```

On a contract upgrade, run `python protocol/generate.py --import-release /absolute/path/to/backend/api/game/release`. Review the manifest, fixtures and generated differences. The importer verifies the descriptor and fixture digests before writing the snapshot. Each release stands alone after import.

For the browser target use Emscripten 4.0.21 and a different build directory. The smoke test requires Python packages websockets 15, Selenium 4 and protobuf 7.35.1, Chrome and a matching ChromeDriver or Selenium Manager. It serves a private loopback fixture and closes the browser and listener.

```sh
emcmake cmake -S protocol -B build/game-protocol-wasm -DCMAKE_BUILD_TYPE=MinSizeRel
cmake --build build/game-protocol-wasm --parallel 2
ctest --test-dir build/game-protocol-wasm --output-on-failure
python tests/game_socket_browser.py --build build/game-protocol-wasm
```

The fixture checks actual binary Hello/Welcome, correlated logout, a switch to channel 2 and rejection of a text frame. To exercise an existing isolated Go listener, serve the resulting `browser_session_test.js`, `browser_session_test.wasm` and a page loading the JS from that origin. Configure the listener with major 1, a 32-byte test content hash containing bytes 0 through 31 and no required features. Run `python tests/game_socket_browser.py --page 'http://127.0.0.1:PORT/?hello'` against the test page. HTTPS test certificates can use the runner's explicit SPKI pin.

## Integration

The Emscripten game target always links the [browser login and character presenter](../src/client/Net/TypedLogin.cpp). Native builds of the protocol library supply the codec, session and test sender to the unit tests; there is no native game transport and native builds do not play. [BrowserConnection.h](BrowserConnection.h) declares no Emscripten types, so native tests can include the presenter headers and double the socket.

1. Construct one [BrowserConnection](BrowserConnection.h) for the active connection, then call `connect("/game/login")`. The browser derives ws/wss from the page origin. Channel handoffs accept a relative, numeric `/game/channel/{channel}` route.
2. From the game loop, wait for `session().state() == DirectSession::State::Open`. Build a zero-initialized `ClientEnvelope`, set the generated `which_body` tag and populate its matching union member. Send Hello first. Command strings/arrays are borrowed for synchronous serialization only. A successful send returns a nonzero request sequence.
3. Drain `session().poll()` on the game loop until it returns empty. Each result owns its decoded strings, repeated values and nested messages until destruction. Correlate `in_reply_to` with the pending action. Only `response_end` completes a reply batch. Push events may interleave between parts. `cancel(sequence)` suppresses remaining replies locally. Disconnect cancels pending requests.
4. A valid Welcome establishes the limit and negotiated features. `session().supports(name)` checks the feature set. SnapshotBegin establishes the field epoch, while the field presenter owns complete snapshot verification and activation. Set the epoch on each field command from the originating UI action. A sender holding an old epoch cannot affect the new field.
5. Envelopes are limited to 64 KiB, with at most 256 pending requests, 256 queued messages and 4 MiB queued bytes. Socket callbacks only enqueue owned bytes. Poll validates sequence, epoch and correlation. A protocol failure closes the browser socket. Reconnecting resets session state and stale browser callbacks are fenced. On remote close, already queued frames are available until drained.

The nanopb runtime contains the unmodified `pb*` sources from tag `nanopb-0.4.9.3`, with its [license](nanopb/LICENSE.txt). The upstream source archive SHA-256 is `968f7cb9690b7a22fd89ce7694628a6863d48b31c75aa93163f4818670bec19a`. Generator and runtime use dynamic fields, 32-bit field sizes and UTF-8 validation. [Upstream release](https://github.com/nanopb/nanopb/releases/tag/nanopb-0.4.9.3)
