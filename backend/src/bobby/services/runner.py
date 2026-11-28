import asyncio
import logging
import time
from collections.abc import Callable, Mapping
from typing import Any

from bobby.domain.effects import Effect, FamilyChanged, PromptChanged, Push, Say
from bobby.services.family_bus import FamilyBus
from bobby.services.voice import VoicePort

logger = logging.getLogger(__name__)


class EffectRunner:
    def __init__(
        self,
        outbox: asyncio.Queue[Effect],
        voice: VoicePort,
        bus: FamilyBus,
        snapshot: Callable[[], Mapping[str, Any]],
        prompt: Callable[[], str],
        debounce: float = 10.0,
        monotonic: Callable[[], float] = time.monotonic,
    ) -> None:
        self._outbox = outbox
        self._voice = voice
        self._bus = bus
        self._snapshot = snapshot
        self._prompt = prompt
        self._debounce = debounce
        self._monotonic = monotonic
        self._prompt_dirty = False
        self._prompt_sent_at: float | None = None

    async def run(self) -> None:
        while True:
            effect = await self._outbox.get()
            await self.handle(effect)
            self._outbox.task_done()

    async def drain(self) -> None:
        while not self._outbox.empty():
            await self.handle(self._outbox.get_nowait())
            self._outbox.task_done()

    async def handle(self, effect: Effect) -> None:
        try:
            match effect:
                case Say(text=text, urgent=urgent):
                    await self._speak(text, urgent)
                case FamilyChanged():
                    await self._bus.broadcast(self._snapshot())
                case PromptChanged():
                    self._prompt_dirty = True
                    await self.flush_prompt()
                case Push():
                    logger.warning("push effect reached the runner: %r", effect)
        except Exception:
            logger.exception("effect failed: %r", effect)

    async def flush_prompt(self) -> None:
        if not (self._prompt_dirty and self._voice.active):
            return
        now = self._monotonic()
        if self._prompt_sent_at is not None and now - self._prompt_sent_at < self._debounce:
            return
        self._prompt_dirty = False
        self._prompt_sent_at = now
        await self._voice.update_prompt(self._prompt())

    async def _speak(self, text: str, urgent: bool) -> None:
        if not self._voice.active:
            logger.info("voice inactive, not saying: %s", text)
            return
        await self._voice.say(text, urgent)
