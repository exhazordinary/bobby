import logging
from collections.abc import Mapping
from typing import Any

from fastapi import WebSocket
from starlette.websockets import WebSocketDisconnect

logger = logging.getLogger(__name__)


class FamilyBus:
    def __init__(self) -> None:
        self._sockets: set[WebSocket] = set()

    @property
    def listeners(self) -> int:
        return len(self._sockets)

    async def connect(self, socket: WebSocket, snapshot: Mapping[str, Any]) -> None:
        await socket.accept()
        self._sockets.add(socket)
        await socket.send_json(snapshot)

    def disconnect(self, socket: WebSocket) -> None:
        self._sockets.discard(socket)

    async def broadcast(self, snapshot: Mapping[str, Any]) -> None:
        for socket in list(self._sockets):
            try:
                await socket.send_json(snapshot)
            except (WebSocketDisconnect, RuntimeError):
                logger.info("dropping closed family socket")
                self.disconnect(socket)
