from secrets import compare_digest
from typing import Annotated

from mcp.server import MCPServer
from mcp.server.transport_security import TransportSecuritySettings
from mcp.types import ToolAnnotations
from pydantic import Field
from starlette.datastructures import Headers
from starlette.responses import JSONResponse
from starlette.types import ASGIApp, Receive, Scope, Send

from bobby.config import Settings
from bobby.domain.contract import Emote
from bobby.domain.persona import live_facts
from bobby.services.hub import Hub

MCP_PATH = "/mcp"


def build_mcp(hub: Hub) -> MCPServer:
    elder, family = hub.elder, hub.family
    mcp = MCPServer(
        name="bobby",
        instructions=f"Tools that let Bobby act in {elder}'s home. They never record care facts.",
    )

    @mcp.tool(
        description=f"Take a photo with Bobby's camera when {elder} wants to show Bobby something."
    )
    async def take_photo() -> str:
        hub.request_photo()
        return "The camera is taking the photo now. It will appear in the family feed."

    @mcp.tool(description="Show a feeling on Bobby's face.")
    async def show_emote(emote: Emote) -> str:
        hub.show_emote(emote)
        return f"Bobby now looks {emote}."

    @mcp.tool(
        description=(
            f"Send a short message from {elder} to {family}. Use only when {elder} clearly asks "
            f"to pass a message on, and use his own words."
        )
    )
    async def send_message_to_family(
        message: Annotated[str, Field(min_length=1, max_length=200)],
    ) -> str:
        hub.message_family(message)
        return f"Message delivered to {family}."

    @mcp.tool(
        description=f"Read today's sensor facts about {elder}: check-in status and routines.",
        annotations=ToolAnnotations(readOnlyHint=True),
    )
    async def get_care_summary() -> str:
        return live_facts(hub.care_view())

    return mcp


class BearerGuard:
    def __init__(self, app: ASGIApp, token: str, prefix: str = MCP_PATH) -> None:
        self._app = app
        self._expected = f"Bearer {token}".encode()
        self._prefix = prefix

    async def __call__(self, scope: Scope, receive: Receive, send: Send) -> None:
        if scope["type"] == "http" and scope["path"].startswith(self._prefix):
            supplied = Headers(scope=scope).get("authorization", "")
            if not compare_digest(supplied.encode(), self._expected):
                response = JSONResponse(
                    {"error": {"code": "UNAUTHORIZED", "message": "invalid bearer token"}},
                    status_code=401,
                    headers={"WWW-Authenticate": "Bearer"},
                )
                await response(scope, receive, send)
                return
        await self._app(scope, receive, send)


def mcp_asgi_app(mcp: MCPServer, settings: Settings) -> ASGIApp:
    security = TransportSecuritySettings(
        allowed_hosts=[settings.public_host, "localhost:*", "127.0.0.1:*"],
    )
    app = mcp.streamable_http_app(
        streamable_http_path=MCP_PATH,
        stateless_http=True,
        json_response=True,
        transport_security=security,
    )
    return BearerGuard(app, settings.mcp_token.get_secret_value())
