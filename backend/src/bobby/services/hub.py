import asyncio
from collections import deque
from collections.abc import Iterable, Sequence

from bobby.config import Settings
from bobby.domain.clock import BobbyClock
from bobby.domain.contract import (
    Alert,
    Command,
    DeviceEvent,
    DeviceStatus,
    Mode,
    Pending,
)
from bobby.domain.effects import Effect, FamilyChanged, Push
from bobby.domain.facts import Fact, fact_from_event

FACT_LOG_SIZE = 200
COMMAND_QUEUE_SIZE = 50


class UnknownDeviceError(LookupError):
    pass


class Hub:
    def __init__(self, settings: Settings, clock: BobbyClock) -> None:
        self.settings = settings
        self.clock = clock
        self.facts: deque[Fact] = deque(maxlen=FACT_LOG_SIZE)
        self.outbox: asyncio.Queue[Effect] = asyncio.Queue()
        self._commands: deque[Command] = deque(maxlen=COMMAND_QUEUE_SIZE)

    def ensure_device(self, device_id: str) -> None:
        if device_id != self.settings.device_id:
            raise UnknownDeviceError(device_id)

    def ingest(self, events: Sequence[DeviceEvent]) -> None:
        now = self.clock.now()
        recorded = [fact for event in events if (fact := fact_from_event(event, now))]
        self.facts.extend(recorded)
        if recorded:
            self.dispatch([FamilyChanged()])

    def push(self, command: Command) -> None:
        self._commands.append(command)

    def drain(self) -> list[Command]:
        commands = list(self._commands)
        self._commands.clear()
        return commands

    def status(self) -> DeviceStatus:
        return DeviceStatus(
            alert=Alert.OK,
            mode=Mode.AWAKE,
            pet_time=self.clock.now().strftime("%H:%M"),
            pending=Pending(message=False, checkin=False),
        )

    def dispatch(self, effects: Iterable[Effect]) -> None:
        for effect in effects:
            if isinstance(effect, Push):
                self.push(effect.command)
            else:
                self.outbox.put_nowait(effect)
