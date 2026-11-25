import unittest
from unittest.mock import AsyncMock, patch

from ws_proxy import MapleStoryProxy


class ProxyDestinationTests(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        self.proxy = MapleStoryProxy({"127.0.0.1:8484": "kitty-login"})

    async def test_connects_to_configured_game_server(self):
        websocket = AsyncMock()
        websocket.recv.return_value = "127.0.0.1:8484"

        with patch("ws_proxy.asyncio.open_connection", side_effect=ConnectionRefusedError) as connect:
            await self.proxy.handle_client(websocket)

        connect.assert_awaited_once_with("kitty-login", 8484)

    async def test_rejects_unlisted_destination_without_opening_socket(self):
        websocket = AsyncMock()
        websocket.recv.return_value = "blocked.invalid:8484"

        with patch("ws_proxy.asyncio.open_connection") as connect:
            await self.proxy.handle_client(websocket)

        connect.assert_not_awaited()
        websocket.close.assert_awaited_once_with(code=1008, reason="Game destination not allowed")
