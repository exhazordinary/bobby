from dataclasses import dataclass

import httpx
from mcp.server import MCPServer

from bobby.config import Settings
from bobby.services.family_bus import FamilyBus
from bobby.services.hub import Hub
from bobby.services.runner import EffectRunner
from bobby.services.vision import PhotoCommenter
from bobby.services.voice import VoicePort


@dataclass(frozen=True, slots=True)
class AppState:
    settings: Settings
    hub: Hub
    voice: VoicePort
    bus: FamilyBus
    runner: EffectRunner
    mcp: MCPServer
    http: httpx.AsyncClient
    commenter: PhotoCommenter
