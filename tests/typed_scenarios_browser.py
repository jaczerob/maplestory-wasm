"""Exercise typed gameplay families with two signed-in characters through the real canvas.

Both accounts need a character already on world 0, in the same field. The mover kills mobs and
loots, chats, whispers, makes a face and forms a party with the observer. The runner saves
screenshots per step and fails if either channel socket closes. Server effects (party rows,
looted mesos) are checked by the caller against service logs and the database.
"""
import argparse
import json
import time
from pathlib import Path

from selenium.webdriver.common.action_chains import ActionChains
from selenium.webdriver.common.keys import Keys

from google.protobuf import descriptor_pool, message_factory
from google.protobuf.descriptor_pb2 import FileDescriptorSet

from field_entry_browser import browser, channel_frames, check, enter, hold

RELEASE = Path(__file__).resolve().parents[1] / "protocol" / "release"
NOISE = {"report_movement", "movement_accepted", "actor_moved", "report_mob_movement_batch", "mob_movement_batch_result"}


def envelope_types():
    """Client and server envelope classes from the imported release descriptor."""
    manifest = json.loads((RELEASE / "manifest.json").read_text())
    pool = descriptor_pool.DescriptorPool()
    for file in FileDescriptorSet.FromString((RELEASE / manifest["descriptor"]).read_bytes()).file:
        pool.Add(file)
    return {d: message_factory.GetMessageClass(pool.FindMessageTypeByName("kitty.game.v1." + name))
            for d, name in (("out", "ClientEnvelope"), ("in", "ServerEnvelope"))}


ENVELOPES = envelope_types()


def bodies(driver, start):
    """Names the non-movement envelope bodies (and delta changes) a driver's channel saw since start."""
    seen = []
    for direction, wire in driver.execute_script("return window.channelFrames")[start:]:
        message = ENVELOPES[direction].FromString(bytes.fromhex(wire or ""))
        body = message.WhichOneof("body")
        if body == "field_delta":
            body += "." + str(message.field_delta.WhichOneof("change"))
        if direction == "out" or body not in NOISE:
            seen.append(f"{direction}:{body}")
    return seen


def say(driver, text):
    """Types one chat-bar line: Enter opens the input, Enter sends it."""
    ActionChains(driver).send_keys(Keys.ENTER).perform()
    time.sleep(0.3)
    ActionChains(driver).send_keys(text).perform()
    time.sleep(0.2)
    ActionChains(driver).send_keys(Keys.ENTER).perform()
    time.sleep(1.2)


def step(log, name, mover, observer, action):
    """Runs one action and records the frames each side sent and received during it."""
    marks = [len(d.execute_script("return window.channelFrames")) for d in (mover, observer)]
    action()
    log[name] = {"mover": bodies(mover, marks[0]), "observer": bodies(observer, marks[1])}


def still_open(driver, label):
    channel = channel_frames(driver)
    assert "closed" not in channel, f"{label} channel closed: {channel}"
    return channel


def run(args):
    mover_account = json.loads(args.account.read_text(encoding="utf-8-sig"))
    observer_account = json.loads(args.observer.read_text(encoding="utf-8-sig"))
    drivers = []
    try:
        observer = browser(args, args.observer_position)
        drivers.append(observer)
        enter(observer, args, observer_account, None)
        mover = browser(args, args.window_position)
        drivers.append(mover)
        enter(mover, args, mover_account, None)
        shot = lambda name: [d.save_screenshot(str(args.out / f"{name}-{who}.png")) for d, who in ((mover, "mover"), (observer, "observer"))]

        say(mover, "/party leave")  # Start party steps from no party; a refusal here is fine.
        say(observer, "/party leave")
        hold(mover, Keys.ARROW_RIGHT, 1.2)  # Walk to the mobs like field_entry_browser.
        for _ in range(args.attack):  # Kill nearby mobs, then sweep the drops with the pickup key.
            hold(mover, Keys.CONTROL, 0.1)
            time.sleep(0.45)
        for direction in (Keys.ARROW_LEFT, Keys.ARROW_RIGHT, Keys.ARROW_LEFT):
            ActionChains(mover).key_down(direction).perform()
            for _ in range(8):
                hold(mover, "z", 0.08)
                time.sleep(0.12)
            ActionChains(mover).key_up(direction).perform()
        shot("loot")
        still_open(mover, "mover after loot")

        steps = {}
        step(steps, "chat", mover, observer, lambda: say(mover, "hello typed field"))
        shot("chat")
        step(steps, "whisper", mover, observer, lambda: say(mover, f"/w {args.observer_name} psst typed"))
        shot("whisper")
        step(steps, "expression", mover, observer, lambda: (hold(mover, Keys.F2, 0.1), time.sleep(0.8)))
        shot("expression")
        step(steps, "party_create", mover, observer, lambda: say(mover, "/party create"))
        step(steps, "party_invite", mover, observer, lambda: say(mover, f"/party invite {args.observer_name}"))
        say(observer, "/party accept")
        time.sleep(1.5)
        step(steps, "party_chat", mover, observer, lambda: say(mover, "/pt hello party"))
        shot("party")

        result = {who: still_open(d, who) for d, who in ((mover, "mover"), (observer, "observer"))}
        result["steps"] = steps
        result["session"] = {who: sorted(set(b for b in bodies(d, 0) if "mob_" not in b and "actor_moved" not in b)) for d, who in ((mover, "mover"), (observer, "observer"))}
        for d, who in ((mover, "mover"), (observer, "observer")):
            (args.out / f"console-{who}.log").write_text(
                "\n".join(row["message"] for row in d.get_log("browser")), encoding="utf-8")
        check(mover, mover_account)
        check(observer, observer_account)
        print(json.dumps(result))
    except Exception:
        for index, d in enumerate(drivers):
            d.save_screenshot(str(args.out / f"scenario-failure-{index}.png"))
            frames = d.execute_script("return window.channelFrames")
            tail = [b for b in bodies(d, max(0, len(frames) - 60)) if "mob_" not in b and "actor_moved" not in b]
            (args.out / f"scenario-failure-{index}.log").write_text(
                "\n".join(tail + [row["message"] for row in d.get_log("browser")]), encoding="utf-8")
        raise
    finally:
        for d in drivers:
            d.quit()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--account", type=Path, required=True, help="mover account JSON")
    parser.add_argument("--observer", type=Path, required=True, help="observer account JSON")
    parser.add_argument("--observer-name", required=True, help="observer character name for whisper and party")
    parser.add_argument("--page", default="https://localhost:18443/web/")
    parser.add_argument("--spki", required=True)
    parser.add_argument("--out", type=Path, required=True, help="screenshot directory")
    parser.add_argument("--settle", type=float, default=8.0, help="seconds to wait for field assets")
    parser.add_argument("--attack", type=int, default=14, help="basic attacks before looting")
    parser.add_argument("--window-position", default="-1900,380")
    parser.add_argument("--observer-position", default="-1900,0")
    parser.add_argument("--headless", action="store_true")
    parser.add_argument("--driver")
    run(parser.parse_args())
    print("Typed loot, chat, whisper, expression and party scenarios kept both sessions open.")


if __name__ == "__main__":
    main()
