"""Run the built WASM session against a local WebSocket peer in a fresh Chrome."""
import argparse
import json
from pathlib import Path
from threading import Thread
from urllib.parse import urlsplit

from google.protobuf import descriptor_pb2, descriptor_pool, message_factory
from selenium import webdriver
from selenium.webdriver.chrome.service import Service
from selenium.webdriver.support.ui import WebDriverWait
from websockets.datastructures import Headers
from websockets.http11 import Response
from websockets.sync.server import serve


def check_page(page, driver_path, certificate_spki=None):
    options = webdriver.ChromeOptions()
    options.add_argument("--headless=new")
    if certificate_spki:
        options.add_argument("--ignore-certificate-errors-spki-list=" + certificate_spki)
    with webdriver.Chrome(service=Service(driver_path), options=options) as driver:
        driver.get(page)
        result = WebDriverWait(driver, 15).until(
            lambda d: d.execute_script("return document.documentElement.dataset.result || false")
        )
        if result != "passed":
            raise SystemExit("Socket verification failed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    target = parser.add_mutually_exclusive_group(required=True)
    target.add_argument("--build", type=Path, help="serve a local complete session fixture")
    target.add_argument("--page", help="test Hello/Welcome on a page served by the real candidate")
    parser.add_argument("--driver")
    parser.add_argument("--certificate-spki", help="trust the isolated test server certificate's SHA256 SPKI pin")
    args = parser.parse_args()
    if args.page:
        check_page(args.page, args.driver, args.certificate_spki)
        print("Candidate browser protocol handshake passed.")
        return
    release = Path(__file__).resolve().parents[1] / "protocol" / "release"
    manifest = json.loads((release / "manifest.json").read_text())
    pool = descriptor_pool.DescriptorPool()
    for file in descriptor_pb2.FileDescriptorSet.FromString((release / manifest["descriptor"]).read_bytes()).file:
        pool.Add(file)
    client = message_factory.GetMessageClass(pool.FindMessageTypeByName("kitty.game.v1.ClientEnvelope"))
    server = message_factory.GetMessageClass(pool.FindMessageTypeByName("kitty.game.v1.ServerEnvelope"))
    assets = {
        "/": ("text/html", b'<!doctype html><script defer src="/browser_session_test.js"></script>'),
        "/browser_session_test.js": ("text/javascript", (args.build / "browser_session_test.js").read_bytes()),
        "/browser_session_test.wasm": ("application/wasm", (args.build / "browser_session_test.wasm").read_bytes()),
    }

    def http(connection, request):
        path = urlsplit(request.path).path
        if path in ("/game/login", "/game/channel/0/2"):
            return None
        if path not in assets:
            return connection.respond(404, "Unknown asset")
        mime, body = assets[path]
        return Response(200, "OK", Headers({"Content-Type": mime, "Content-Length": str(len(body))}), body)

    received = []

    def peer(ws):
        if ws.request.path == "/game/channel/0/2":
            received.append("channel")
            ws.send("invalid text message")
            return
        hello = client.FromString(ws.recv(timeout=8))
        if hello.sequence != 1 or hello.hello.client_build != "browser-interop" or hello.hello.major != 1:
            raise ValueError("Invalid client hello")
        received.append("hello")
        reply = server(sequence=1, in_reply_to=1, response_end=True)
        reply.welcome.major = 1
        reply.welcome.content_source_hash = hello.hello.content_source_hash
        reply.welcome.max_message_bytes = 65536
        ws.send(reply.SerializeToString())
        logout = client.FromString(ws.recv(timeout=8))
        if logout.sequence != 2 or logout.WhichOneof("body") != "logout":
            raise ValueError("Invalid client logout")
        received.append("logout")
        reply = server(sequence=2, in_reply_to=2, response_end=True)
        reply.logged_out.SetInParent()
        ws.send(reply.SerializeToString())

    with serve(peer, "127.0.0.1", 0, process_request=http, max_size=65536) as endpoint:
        thread = Thread(target=endpoint.serve_forever, daemon=True)
        thread.start()
        try:
            check_page(f"http://127.0.0.1:{endpoint.socket.getsockname()[1]}/", args.driver)
            if received != ["hello", "logout", "channel"]:
                raise SystemExit(f"Unexpected message trace: {received}")
        finally:
            endpoint.shutdown()
            thread.join()
    print("Browser hello, correlated logout, channel reconnect and text rejection passed.")


if __name__ == "__main__":
    main()
