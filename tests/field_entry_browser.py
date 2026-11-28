"""Drive a disposable account from sign-in into a typed field and walk, through the real canvas.

The account must have no character on world 0. The runner creates one, enters channel 2, walks
right and saves screenshots. It records socket paths and frame counts only.
"""
import argparse
import json
import time
from pathlib import Path

from selenium import webdriver
from selenium.webdriver.chrome.service import Service
from selenium.webdriver.common.action_chains import ActionChains
from selenium.webdriver.common.keys import Keys
from selenium.webdriver.support.ui import WebDriverWait

from login_presenter_browser import ROSTER, WORLD, LOGIN, click, edit_field, screen, submit

TRACE = """
window.socketTrace = [];
window.channelFrames = [];  // [direction, hex] per binary channel message, for decoding by tests.
const frameHex = d => {
    const bytes = d instanceof ArrayBuffer ? new Uint8Array(d)
        : ArrayBuffer.isView(d) ? new Uint8Array(d.buffer, d.byteOffset, d.byteLength) : null;
    return bytes && Array.from(bytes, b => b.toString(16).padStart(2, '0')).join('');
};
const NativeWebSocket = window.WebSocket;
window.WebSocket = class extends NativeWebSocket {
    constructor(...args) {
        super(...args);
        const entry = {url: new URL(this.url).pathname, sent: 0, received: 0, text: 0};
        this.trace = entry;
        socketTrace.push(entry);
        this.addEventListener('message', e => {
            if (typeof e.data === 'string') return entry.text++;
            entry.received++;
            if (entry.url.startsWith('/game/channel')) channelFrames.push(['in', frameHex(e.data)]);
        });
        this.addEventListener('close', e => entry.closed = e.code);
    }
    send(data) {
        typeof data === 'string' ? this.trace.text++ : this.trace.sent++;
        if (typeof data !== 'string' && this.trace.url.startsWith('/game/channel')) channelFrames.push(['out', frameHex(data)]);
        return super.send(data);
    }
};
"""


def channel_frames(driver):
    rows = [r for r in driver.execute_script("return window.socketTrace") if r["url"] == "/game/channel/0/2"]
    return rows[0] if rows else {"sent": 0, "received": 0, "text": 0}


def hold(driver, key, seconds):
    ActionChains(driver).key_down(key).perform()
    time.sleep(seconds)
    ActionChains(driver).key_up(key).perform()


def browser(args, position):
    opts = webdriver.ChromeOptions()
    for flag in ["--no-first-run", "--window-size=1280,820", f"--window-position={position}",
                 "--ignore-certificate-errors-spki-list=" + args.spki]:
        opts.add_argument(flag)
    if args.headless:
        opts.add_argument("--headless=new")
        opts.add_argument("--enable-unsafe-swiftshader")
    opts.set_capability("goog:loggingPrefs", {"browser": "ALL"})
    driver = webdriver.Chrome(options=opts, service=Service(args.driver))
    driver.execute_cdp_cmd("Emulation.setDeviceMetricsOverride",
                           dict(width=1280, height=720, deviceScaleFactor=1, mobile=False))
    driver.execute_cdp_cmd("Page.addScriptToEvaluateOnNewDocument", {"source": TRACE})
    return driver


def enter(driver, args, account, create):
    """Sign in, optionally create a character, and wait until the field is ready."""
    driver.get(args.page)
    screen(driver, LOGIN)
    submit(driver, account["username"], account["password"])
    screen(driver, WORLD)
    click(driver, 551, 322)
    click(driver, 777, 273)
    if create:
        time.sleep(3)  # An empty roster has no enabled Start button to wait for.
        click(driver, 464, 629)
        time.sleep(1.5)
        edit_field(driver, 800, 293, create, True)
        time.sleep(1.5)
        click(driver, 775, 549)
    screen(driver, ROSTER)
    click(driver, 945, 487)
    WebDriverWait(driver, 60).until(lambda d: channel_frames(d)["sent"] >= 3)  # Hello, EnterChannel, FieldReady
    time.sleep(args.settle)


def check(driver, account):
    notice = driver.execute_script('return document.getElementById("game-login-notice")?.textContent || ""')
    assert not notice, f"Unexpected notice: {notice}"
    trace = driver.execute_script("return window.socketTrace")
    assert {row["url"] for row in trace} == {"/assets-ws", "/game/login", "/game/channel/0/2"}, trace
    assert all(row["text"] == 0 for row in trace if row["url"].startswith("/game/")), trace
    logs = driver.get_log("browser")
    assert all(account["password"] not in row["message"] for row in logs), "Secret appeared in console"
    for row in logs:
        if "Typed " in row["message"]:
            print(row["message"].split("[stdout]")[-1].strip().strip('"'))
    return logs


def run(args):
    account = json.loads(args.account.read_text(encoding="utf-8-sig"))
    observer_account = json.loads(args.observer.read_text(encoding="utf-8-sig")) if args.observer else None
    drivers = []
    try:
        observer = None
        if observer_account:
            observer = browser(args, args.observer_position)
            drivers.append(observer)
            enter(observer, args, observer_account, args.observer_create)
        driver = browser(args, args.window_position)
        drivers.append(driver)
        enter(driver, args, account, args.create)
        driver.save_screenshot(str(args.out / "field-arrived.png"))
        seen = channel_frames(observer)["received"] if observer else 0
        before = channel_frames(driver)["sent"]
        hold(driver, Keys.ARROW_RIGHT, 1.2)
        hold(driver, Keys.ALT, 0.2)
        time.sleep(1.0)
        driver.save_screenshot(str(args.out / "field-walked.png"))
        after = channel_frames(driver)
        assert after["sent"] > before, after
        check(driver, account)
        result = {"channel": after, "movement_frames": after["sent"] - before}
        for index in range(args.attack):
            hold(driver, Keys.CONTROL, 0.1)
            time.sleep(0.45)
            driver.save_screenshot(str(args.out / f"attack-{index + 1}.png"))
        if args.attack:
            check(driver, account)
        if args.npc:
            for index, point in enumerate(args.npc.split(";"), 1):
                x, y = (int(n) for n in point.split(","))
                click(driver, x, y)
                time.sleep(2.5)
                driver.save_screenshot(str(args.out / f"npc-{index}.png"))
            check(driver, account)
        if args.portal:
            for step in args.portal.split(","):
                direction, seconds = step.split(":")
                hold(driver, Keys.ARROW_LEFT if direction == "left" else Keys.ARROW_RIGHT, float(seconds))
            hold(driver, Keys.ARROW_UP, 0.3)
            time.sleep(args.settle)
            driver.save_screenshot(str(args.out / "field-portal.png"))
            check(driver, account)
        if observer:
            observer.save_screenshot(str(args.out / "observer.png"))
            check(observer, observer_account)
            result["observer_frames"] = channel_frames(observer)["received"] - seen
            assert result["observer_frames"] > 0, result
        print(json.dumps(result))
    except Exception:
        for index, d in enumerate(drivers):
            d.save_screenshot(str(args.out / f"field-failure-{index}.png"))
            for row in d.get_log("browser"):
                if "Typed field" in row["message"]:
                    print(index, row["message"])
        raise
    finally:
        for d in drivers:
            d.quit()

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--account", type=Path, required=True, help="disposable account JSON")
    parser.add_argument("--page", default="https://localhost:18443/web/")
    parser.add_argument("--spki", required=True)
    parser.add_argument("--create", help="create this character before selecting it")
    parser.add_argument("--out", type=Path, required=True, help="screenshot directory")
    parser.add_argument("--settle", type=float, default=6.0, help="seconds to wait for field assets")
    parser.add_argument("--window-position", default="-1900,380")
    parser.add_argument("--observer", type=Path, help="second disposable account that watches the mover")
    parser.add_argument("--observer-create", help="create the observer's character first")
    parser.add_argument("--observer-position", default="-1900,0")
    parser.add_argument("--portal", help="comma-separated DIRECTION:SECONDS walks before pressing Up at a portal")
    parser.add_argument("--npc", help="semicolon-separated X,Y clicks: the NPC, then dialogue buttons")
    parser.add_argument("--attack", type=int, default=0, help="basic attacks to perform after walking")
    parser.add_argument("--headless", action="store_true")
    parser.add_argument("--driver")
    run(parser.parse_args())
    print("Typed sign-in, character creation, field entry and movement passed.")


if __name__ == "__main__":
    main()
