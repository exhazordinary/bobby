from dataclasses import dataclass
from typing import Protocol


class VoiceError(RuntimeError):
    pass


@dataclass(frozen=True, slots=True)
class VoiceSession:
    agent_id: str
    channel: str


class VoicePort(Protocol):
    @property
    def active(self) -> bool: ...

    async def start(self, channel: str, prompt: str) -> VoiceSession: ...

    async def stop(self) -> None: ...

    async def say(self, text: str, urgent: bool = False) -> None: ...

    async def update_prompt(self, prompt: str) -> None: ...

    async def aclose(self) -> None: ...


class OfflineVoice:
    @property
    def active(self) -> bool:
        return False

    async def start(self, channel: str, prompt: str) -> VoiceSession:
        raise VoiceError("voice is offline")

    async def stop(self) -> None:
        return None

    async def say(self, text: str, urgent: bool = False) -> None:
        raise VoiceError("voice is offline")

    async def update_prompt(self, prompt: str) -> None:
        raise VoiceError("voice is offline")

    async def aclose(self) -> None:
        return None
