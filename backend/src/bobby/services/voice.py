from typing import Protocol


class VoiceError(RuntimeError):
    pass


class VoicePort(Protocol):
    @property
    def active(self) -> bool: ...

    async def say(self, text: str) -> None: ...

    async def update_prompt(self, prompt: str) -> None: ...


class OfflineVoice:
    @property
    def active(self) -> bool:
        return False

    async def say(self, text: str) -> None:
        raise VoiceError("voice is offline")

    async def update_prompt(self, prompt: str) -> None:
        raise VoiceError("voice is offline")
