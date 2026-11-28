"""Drive the candidate's real login canvas. Use a disposable account for a live run."""
import argparse
import asyncio
import json
import time
from io import BytesIO
from pathlib import Path
from threading import Thread
from urllib.parse import quote

from aiohttp import web
from google.protobuf import descriptor_pb2, descriptor_pool, message_factory
from PIL import Image
from selenium import webdriver
from selenium.webdriver.chrome.service import Service
from selenium.webdriver.common.action_chains import ActionChains
from selenium.webdriver.common.keys import Keys
from selenium.webdriver.support.ui import WebDriverWait

ROOT = Path(__file__).resolve().parents[1]
LOGIN = [(1150, 500, (238, 117, 70)), (900, 263, (65, 80, 102))]  # Log in button and panel header.
WORLD = [(718, 277, (138, 178, 0)), (837, 278, (138, 178, 0))]
ROSTER = [(1000, 668, (238, 117, 70)), (950, 250, (30, 39, 44))]  # Start button and character panel.


def envelopes():
    release = ROOT / "protocol/release"
    manifest = json.loads((release / "manifest.json").read_text())
    pool = descriptor_pool.DescriptorPool()
    for file in descriptor_pb2.FileDescriptorSet.FromString((release / manifest["descriptor"]).read_bytes()).file:
        pool.Add(file)
    return [message_factory.GetMessageClass(pool.FindMessageTypeByName("kitty.game.v1." + name))
            for name in ("ClientEnvelope", "ServerEnvelope")]


class Transcript:
    def __init__(self, build, assets):
        self.build, self.assets = build, assets
        self.client, self.server = envelopes()
        self.actions = []
        self.created = False
        self.codes = 0
        self.operation_ids = set()

    async def http(self, request):
        path = request.path
        if path == "/web/":
            return web.FileResponse(ROOT / "web/index.html")
        if path == "/web/config.json":
            return web.json_response({"AssetsServerPath": "/assets-ws"})
        if path in ("/build/JourneyClient.js", "/build/JourneyClient.wasm"):
            return web.FileResponse(self.build / Path(path).name)
        if path == "/api/auth/password" and request.method == "POST":
            body = await request.json()
            assert body == {"username": "BrowserTest", "password": "PresenterSecret"}
            reply = web.json_response({"status": "ok"})
            reply.set_cookie("session", "test-account", httponly=True)
            return reply
        if request.cookies.get("session") != "test-account":
            return web.json_response({"error": {"message": "Session expired."}}, status=401)
        if path == "/api/auth/csrf":
            return web.json_response({"csrf_token": "fixture-token"})
        if path == "/api/auth/session":
            return web.json_response({"user": {"username": "BrowserTest"}})
        if path == "/api/play/tickets" and request.method == "POST":
            assert request.headers["X-CSRF-Token"] == "fixture-token"
            assert request.query["protocol"] == "kitty.game.v1"
            return web.json_response({"ticket": "example-login-ticket", "protocol": "kitty.game.v1",
                                      "websocket_path": "/game/login"}, status=201)
        raise web.HTTPNotFound()

    def roster(self, out):
        r = out.characters_listed
        r.world_id, r.channel_id, r.character_slots = 0, 2, 1
        r.selection_code_policy = 3 if self.codes else 2
        if self.created:
            c = r.characters.add(character_id=17, name="BrowserHero", level=1)
            c.appearance.face_id, c.appearance.hair_id = 20000, 30000
            r.selection_details.add(character_id=17, strength=4, dexterity=4, intelligence=4, luck=4)
        o = r.creation_options.add(job_family=1, gender=0)
        for key, value in dict(face_ids=20000, hair_ids=30000, skin_colors=0, hair_colors=0,
                               top_item_ids=1040002, bottom_item_ids=1060002, shoes_item_ids=1072001,
                               weapon_item_ids=1302000).items():
            getattr(o, key).append(value)

    async def socket(self, request):
        ws = web.WebSocketResponse()
        await ws.prepare(request)
        sequence = 0
        async for frame in ws:
            cmd = self.client.FromString(frame.data)
            kind = cmd.WhichOneof("body")
            self.actions.append(kind)
            sequence += 1
            out = self.server(sequence=sequence, in_reply_to=cmd.sequence, response_end=True)
            if kind == "hello":
                assert len(cmd.hello.content_source_hash) == 32
                out.welcome.major, out.welcome.max_message_bytes = 1, 65536
                out.welcome.content_source_hash = cmd.hello.content_source_hash
            elif kind == "authenticate":
                assert cmd.authenticate.login_ticket == "example-login-ticket"
                if self.actions.count("authenticate") == 1:
                    out.error.code, out.error.safe_message = 3, "Account admission was rejected"
                else:
                    world = out.authenticated.worlds.add(world_id=0, name="Test World")
                    world.channels.add(channel_id=2, name="Channel 2", available=True)
            elif kind == "select_world":
                assert cmd.select_world.channel_id == 2
                self.roster(out)
            elif kind == "check_name":
                out.name_checked.name = cmd.check_name.name
                out.name_checked.available = cmd.check_name.name != "TakenName"
            elif kind in ("create_character", "register_selection_code", "delete_character"):
                assert len(cmd.operation_id) == 16 and cmd.operation_id not in self.operation_ids
                self.operation_ids.add(cmd.operation_id)
                out.response_end = False
                if kind == "create_character":
                    assert cmd.create_character.name == "BrowserHero" and cmd.create_character.weapon_item_id == 1302000
                    self.created = True
                    out.character_created.character.character_id = 17
                elif kind == "register_selection_code":
                    assert len(cmd.register_selection_code.code) >= 4
                    self.codes = 1
                    out.selection_code_registered.character_id = 17
                else:
                    self.created = False
                    out.character_deleted.character_id = 17
                await ws.send_bytes(out.SerializeToString())
                sequence += 1
                out = self.server(sequence=sequence, in_reply_to=cmd.sequence, response_end=True)
                self.roster(out)
            elif kind == "select_character":
                assert cmd.select_character.character_id == 17 and len(cmd.select_character.verification_code) >= 4
                self.codes += 1
                if self.codes == 2:
                    out.error.code, out.error.safe_message = 3, "Selection code was rejected"
                else:
                    out.handoff.world_id, out.handoff.channel_id = 0, 2
                    out.handoff.channel_ticket = "example-channel-ticket"
                    out.handoff.websocket_path = "/game/channel/0/2"
                    out.handoff.expires_unix_ms = int(time.time() * 1000 + 60000)
            elif kind == "enter_channel":
                assert request.path == "/game/channel/0/2" and cmd.enter_channel.channel_ticket == "example-channel-ticket"
                out.field_epoch = 1
                out.snapshot_begin.snapshot_id = 1
            else:
                raise AssertionError("Unexpected command " + kind)
            await ws.send_bytes(out.SerializeToString())
            if kind == "select_character" and self.codes > 2:
                break
        await ws.close()
        return ws

    async def start(self, port):
        @web.middleware
        async def isolated(request, handler):
            response = await handler(request)
            response.headers.update({"Cross-Origin-Opener-Policy": "same-origin",
                                     "Cross-Origin-Embedder-Policy": "require-corp"})
            return response
        app = web.Application(middlewares=[isolated])
        app.router.add_get("/game/{route:.*}", self.socket)
        app.router.add_route("*", "/{path:.*}", self.http)
        runner = web.AppRunner(app, access_log=None)
        await runner.setup()
        site = web.TCPSite(runner, "127.0.0.1", port)
        await site.start()
        port = runner.addresses[0][1]
        return runner, f"http://127.0.0.1:{port}/web/?assets_url=" + quote(self.assets, safe="")


def click(driver, x, y):
    action = ActionChains(driver)
    action.w3c_actions.pointer_action.move_to_location(x, y)
    action.click().perform()


def screen(driver, points):
    def visible(browser):
        image = Image.open(BytesIO(browser.get_screenshot_as_png())).convert("RGB")
        return all(all(abs(v - w) <= 20 for v, w in zip(image.getpixel((x, y)), rgb))
                   for x, y, rgb in points)
    WebDriverWait(driver, 120, poll_frequency=0.5).until(visible)


def notice(driver, substring):
    WebDriverWait(driver, 20).until(lambda d: substring.lower() in d.execute_script(
        'return (document.getElementById("game-login-notice")?.textContent || "").toLowerCase()'))


def edit_field(driver, x, y, text, enter=False):
    # A touch on the authored input opens the browser's real editor, including password-manager semantics.
    def focused(browser):
        browser.execute_cdp_cmd("Input.dispatchTouchEvent", {"type": "touchStart", "touchPoints": [{"x": x, "y": y}]})
        browser.execute_cdp_cmd("Input.dispatchTouchEvent", {"type": "touchEnd", "touchPoints": []})
        return browser.execute_script('return document.activeElement.id === "game-editor"')
    WebDriverWait(driver, 15).until(focused)
    editor = driver.switch_to.active_element
    editor.send_keys(Keys.CONTROL, "a", Keys.NULL)
    editor.send_keys(text)
    if enter:
        editor.send_keys(Keys.ENTER)


def submit(driver, username, password):
    edit_field(driver, 1000, 330, username)
    edit_field(driver, 1000, 390, password, True)


def run(args, page, fixture=None):
    opts = webdriver.ChromeOptions()
    for flag in ["--headless=new", "--enable-unsafe-swiftshader", "--no-first-run", "--window-size=1280,820",
                 "--disk-cache-size=16777216", "--ignore-certificate-errors-spki-list=" + args.spki]:
        opts.add_argument(flag)
    opts.set_capability("goog:loggingPrefs", {"browser": "ALL"})
    if args.profile:
        opts.add_argument("--user-data-dir=" + str(args.profile.resolve()))
    with webdriver.Chrome(options=opts, service=Service(args.driver)) as driver:
        try:
            driver.execute_cdp_cmd("Emulation.setDeviceMetricsOverride",
                                   dict(width=1280, height=720, deviceScaleFactor=1, mobile=False))
            # Record socket destinations and frame types only. Account credentials and ticket bytes stay private.
            driver.execute_cdp_cmd("Page.addScriptToEvaluateOnNewDocument", {"source": """
                window.socketTrace = [];
                const NativeWebSocket = window.WebSocket;
                window.WebSocket = class extends NativeWebSocket {
                    constructor(...args) {
                        super(...args);
                        const entry = {url: new URL(this.url).pathname, binarySent: 0, binaryReceived: 0, textFrames: 0};
                        this.trace = entry;
                        socketTrace.push(entry);
                        this.addEventListener('message', e => {
                            if (entry.url.startsWith('/game/')) {
                                if (typeof e.data === 'string') entry.textFrames++;
                                else entry.binaryReceived++;
                            }
                        });
                    }
                    send(data) {
                        if (this.trace.url.startsWith('/game/')) {
                            if (typeof data === 'string') this.trace.textFrames++;
                            else this.trace.binarySent++;
                        }
                        return super.send(data);
                    }
                };
            """})
            driver.get(page)
            screen(driver, LOGIN)
            if fixture:
                click(driver, 757, 338)
                notice(driver, "Session expired")
                dismiss(driver)
                submit(driver, "BrowserTest", "PresenterSecret")
                notice(driver, "Account admission was rejected")
                dismiss(driver)
                click(driver, 757, 338)
            else:
                account = json.loads(args.account.read_text(encoding="utf-8-sig"))
                submit(driver, account["username"], account["password"])
            screen(driver, WORLD)
            click(driver, 551, 322)
            click(driver, 777, 273)
            if fixture:
                exercise_roster(driver, fixture)
            else:
                screen(driver, ROSTER)
                click(driver, 945, 487)
                notice(driver, args.channel_result)
            if args.compact_screen:
                driver.execute_cdp_cmd("Emulation.setDeviceMetricsOverride",
                                       dict(width=740, height=390, deviceScaleFactor=1, mobile=False))
                time.sleep(0.5)
                driver.save_screenshot(str(args.compact_screen))
            trace = driver.execute_script("return window.socketTrace")
            assert {row["url"] for row in trace} == {"/assets-ws", "/game/login", "/game/channel/0/2"}, trace
            assert all(row["binarySent"] >= 2 and row["binaryReceived"] >= 2 and row["textFrames"] == 0
                       for row in trace if row["url"].startswith("/game/")), trace
            logs = driver.get_log("browser")
            secrets = (["PresenterSecret", "example-login-ticket", "example-channel-ticket", "fixture-token"]
                       if fixture else [account["password"]])
            assert all(secret not in row["message"] for row in logs for secret in secrets), "Secret appeared in console"
        except Exception:
            if args.failure_screen:
                driver.save_screenshot(str(args.failure_screen))
            raise


def dismiss(driver):
    click(driver, 572, 369)


def exercise_roster(driver, fixture):
    def sent(kind, count=1):
        WebDriverWait(driver, 12).until(lambda _: fixture.actions.count(kind) >= count)
        time.sleep(0.4)
    sent("select_world")
    click(driver, 464, 629)
    edit_field(driver, 800, 293, "TakenName", True)
    sent("check_name")
    dismiss(driver)
    edit_field(driver, 800, 293, "BrowserHero", True)
    sent("check_name", 2)
    click(driver, 775, 549)
    sent("create_character")
    screen(driver, ROSTER)
    click(driver, 611, 629)
    ActionChains(driver).send_keys(Keys.ESCAPE).perform()
    assert "delete_character" not in fixture.actions
    click(driver, 611, 629)
    ActionChains(driver).send_keys(Keys.ENTER).perform()
    sent("delete_character")
    click(driver, 464, 629)
    edit_field(driver, 800, 293, "BrowserHero", True)
    sent("check_name", 3)
    click(driver, 775, 549)
    sent("create_character", 2)
    screen(driver, ROSTER)
    # Registration and selection use the real shuffled keypad. The fixture accepts any four digits.
    def code():
        click(driver, 945, 487)
        for _ in range(4):
            click(driver, 590, 321)
        click(driver, 668, 488)
    click(driver, 945, 487)
    click(driver, 605, 488)
    assert "register_selection_code" not in fixture.actions
    code()
    sent("register_selection_code")
    code()
    notice(driver, "Selection code was rejected")
    dismiss(driver)
    code()
    notice(driver, "Channel connected")
    assert fixture.actions[-2:] == ["hello", "enter_channel"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--build", type=Path, help="run the scripted account and socket transcript")
    group.add_argument("--account", type=Path, help="disposable live account JSON")
    parser.add_argument("--page", default="https://localhost:18443/web/")
    parser.add_argument("--assets", default="wss://localhost:18443/assets-ws")
    parser.add_argument("--fixture-port", type=int, default=0)
    parser.add_argument("--channel-result", default="channel")
    parser.add_argument("--spki", required=True)
    parser.add_argument("--driver")
    parser.add_argument("--profile", type=Path)
    parser.add_argument("--failure-screen", type=Path)
    parser.add_argument("--compact-screen", type=Path, help="inspect the final notice at a 740 x 390 viewport")
    args = parser.parse_args()
    if args.account:
        run(args, args.page)
        print("Live HTTP account login, world, roster and channel response passed.")
        return
    fixture = Transcript(args.build.resolve(), args.assets)
    loop = asyncio.new_event_loop()
    thread = Thread(target=loop.run_forever)
    thread.start()
    runner = None
    try:
        runner, url = asyncio.run_coroutine_threadsafe(fixture.start(args.fixture_port), loop).result(10)
        run(args, url, fixture)
        print("Scripted real-canvas login, roster, PIC, rejection, retry and handoff passed.")
    finally:
        if runner:
            asyncio.run_coroutine_threadsafe(runner.cleanup(), loop).result(10)
        loop.call_soon_threadsafe(loop.stop)
        thread.join()
        loop.close()


if __name__ == "__main__":
    main()

