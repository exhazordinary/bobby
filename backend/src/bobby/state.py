from dataclasses import dataclass

from bobby.config import Settings
from bobby.services.hub import Hub


@dataclass(frozen=True, slots=True)
class AppState:
    settings: Settings
    hub: Hub
