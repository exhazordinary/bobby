import asyncio
import time
import uuid
from collections import deque
from collections.abc import Callable, Iterable, Sequence
from dataclasses import dataclass, replace
from datetime import datetime
from typing import Literal

from bobby.config import Settings
from bobby.domain import lines
from bobby.domain.care import CareEngine
from bobby.domain.clock import BobbyClock
from bobby.domain.contract import (
    Alert,
    BirthdayCommand,
    Blow,
    Button,
    CallEndedCommand,
    Command,
    DeliverCommand,
    DeviceEvent,
    DeviceStatus,
    Emote,
    EmoteCommand,
    IncomingCallCommand,
    Mode,
    Pending,
    Pir,
    TakePhotoCommand,
    Touch,
)
from bobby.domain.effects import Effect, FamilyChanged, PromptChanged, Push, Say
from bobby.domain.facts import Fact, fact_from_event, photo_fact
from bobby.domain.persona import CareView
from bobby.domain.routines import RoutineBook, default_routines
from bobby.services.snapshot import (
    CallState,
    FactItem,
    FamilySnapshot,
    MessageItem,
    PhotoItem,
    RoutineItem,
    alert_reason,
)

FACT_LOG_SIZE = 200
SNAPSHOT_FACTS = 30
SNAPSHOT_MESSAGES = 20
MESSAGE_LOG_SIZE = 50
PHOTO_LOG_SIZE = 12
COMMAND_QUEUE_SIZE = 50
GREETING_COOLDOWN_SECONDS = 600.0


class UnknownDeviceError(LookupError):
    pass


@dataclass(slots=True)
class Message:
    direction: Literal["to_elder", "to_family"]
    sender: str
    text: str
    at: datetime
    read: bool = False
    id: str = ""

    def __post_init__(self) -> None:
        self.id = self.id or uuid.uuid4().hex

    def item(self) -> MessageItem:
        return MessageItem(
            id=self.id,
            direction=self.direction,
            sender=self.sender,
            text=self.text,
            at=f"{self.at:%H:%M}",
            read=self.read,
        )


@dataclass(frozen=True, slots=True)
class Photo:
    id: str
    jpeg: bytes
    at: datetime
    caption: str | None = None

    def item(self) -> PhotoItem:
        return PhotoItem(id=self.id, at=f"{self.at:%H:%M}", caption=self.caption)


class Hub:
    def __init__(
        self,
        settings: Settings,
        clock: BobbyClock,
        monotonic: Callable[[], float] = time.monotonic,
    ) -> None:
        self.settings = settings
        self.clock = clock
        self.outbox: asyncio.Queue[Effect] = asyncio.Queue()
        self._monotonic = monotonic
        self._commands: deque[Command] = deque(maxlen=COMMAND_QUEUE_SIZE)
        self._init_state()

    def _init_state(self) -> None:
        now = self.clock.now()
        self.care = CareEngine(now, elder=self.elder)
        self.routines = RoutineBook(default_routines(self.elder), now.date(), family=self.family)
        self.facts: deque[Fact] = deque(maxlen=FACT_LOG_SIZE)
        self.messages: deque[Message] = deque(maxlen=MESSAGE_LOG_SIZE)
        self.photos: deque[Photo] = deque(maxlen=PHOTO_LOG_SIZE)
        self.birthday: str | None = None
        self.call: CallState = "idle"
        self._commands.clear()
        self._greeted_at: float | None = None

    @property
    def elder(self) -> str:
        return self.settings.elder_name

    @property
    def family(self) -> str:
        return self.settings.family_name

    def ensure_device(self, device_id: str) -> None:
        if device_id != self.settings.device_id:
            raise UnknownDeviceError(device_id)

    def reset(self) -> None:
        self._init_state()
        self.dispatch([FamilyChanged(), PromptChanged()])

    def ingest(self, events: Sequence[DeviceEvent]) -> None:
        now = self.clock.now()
        effects: list[Effect] = []
        for event in events:
            effects.extend(self._react(event))
            fact = fact_from_event(event, now)
            if fact is not None:
                effects.extend(self.record(fact))
        self.dispatch(effects)

    def record(self, fact: Fact) -> list[Effect]:
        self.facts.append(fact)
        return [*self.care.observe(fact), *self.routines.observe(fact), FamilyChanged()]

    def tick(self) -> None:
        now = self.clock.now()
        self.dispatch([*self.care.tick(now), *self.routines.tick(now)])

    def add_photo(self, jpeg: bytes) -> Photo:
        photo = Photo(uuid.uuid4().hex, jpeg, self.clock.now())
        self.photos.append(photo)
        self.dispatch(self.record(photo_fact(photo.at)))
        return photo

    def photo(self, photo_id: str) -> Photo | None:
        return next((p for p in self.photos if p.id == photo_id), None)

    def caption_photo(self, photo_id: str, caption: str) -> None:
        for index, photo in enumerate(self.photos):
            if photo.id == photo_id:
                self.photos[index] = replace(photo, caption=caption)
                self.dispatch([Say(caption), FamilyChanged()])
                return

    def request_photo(self) -> None:
        self.push(TakePhotoCommand())

    def show_emote(self, emote: Emote) -> None:
        self.push(EmoteCommand(name=emote))

    def message_family(self, text: str) -> Message:
        message = Message("to_family", self.elder, text, self.clock.now(), read=True)
        self.messages.append(message)
        self.dispatch([FamilyChanged()])
        return message

    def message_elder(self, text: str) -> Message:
        message = Message("to_elder", self.family, text, self.clock.now())
        self.messages.append(message)
        self.dispatch([Push(DeliverCommand(sender=self.family)), FamilyChanged(), PromptChanged()])
        return message

    @property
    def unread(self) -> Message | None:
        return next((m for m in self.messages if m.direction == "to_elder" and not m.read), None)

    def start_birthday(self, name: str) -> None:
        self.birthday = name
        self.dispatch([Push(BirthdayCommand(name=name)), FamilyChanged()])

    def call_started(self) -> None:
        self.call = "active"
        self.dispatch([Push(IncomingCallCommand(sender=self.family)), FamilyChanged()])

    def call_ended(self) -> None:
        self.call = "idle"
        self.dispatch([Push(CallEndedCommand()), FamilyChanged()])

    def push(self, command: Command) -> None:
        self._commands.append(command)

    def drain(self) -> list[Command]:
        commands = list(self._commands)
        self._commands.clear()
        return commands

    def status(self) -> DeviceStatus:
        return DeviceStatus(
            alert=self.care.alert,
            mode=Mode.SLEEPING if self.care.asleep else Mode.AWAKE,
            pet_time=self.clock.now().strftime("%H:%M"),
            pending=Pending(
                message=self.unread is not None,
                checkin=self.care.alert is not Alert.OK or self.routines.any_due,
            ),
        )

    def care_view(self) -> CareView:
        return CareView(
            now=self.clock.now(),
            elder=self.elder,
            family=self.family,
            alert=self.care.alert,
            asleep=self.care.asleep,
            last_fact=self.care.last_fact,
            routines=self.routines.view(),
            unread_message=self.unread is not None,
        )

    def snapshot(self, voice: bool = False) -> FamilySnapshot:
        care = self.care
        return FamilySnapshot(
            elder=self.elder,
            family=self.family,
            pet_time=self.clock.now().strftime("%H:%M"),
            alert=care.alert,
            alert_reason=alert_reason(care.alert, self.elder, care.last_activity),
            asleep=care.asleep,
            last_fact=FactItem.of(care.last_fact) if care.last_fact else None,
            facts=[FactItem.of(fact) for fact in reversed(self.facts)][:SNAPSHOT_FACTS],
            routines=[
                RoutineItem(
                    key=s.routine.key,
                    label=s.routine.label,
                    due=f"{s.routine.at:%H:%M}",
                    state=s.state.value,
                    done_at=f"{s.done_at:%H:%M}" if s.done_at else None,
                )
                for s in self.routines.statuses
            ],
            messages=[m.item() for m in reversed(self.messages)][:SNAPSHOT_MESSAGES],
            photos=[p.item() for p in reversed(self.photos)],
            call=self.call,
            birthday=self.birthday,
            voice=voice,
        )

    def dispatch(self, effects: Iterable[Effect]) -> None:
        markers: set[Effect] = set()
        for effect in effects:
            match effect:
                case Push(command=command):
                    self.push(command)
                case FamilyChanged() | PromptChanged():
                    if effect not in markers:
                        markers.add(effect)
                        self.outbox.put_nowait(effect)
                case Say():
                    self.outbox.put_nowait(effect)

    def _react(self, event: DeviceEvent) -> list[Effect]:
        match event:
            case Pir() if self._may_greet():
                return [Say(lines.greeting(self.elder))]
            case Button(id="left", action="press"):
                return [Say(lines.im_okay(self.elder, self.family))]
            case Button(id="right", action="hold"):
                if self.call == "idle":
                    self.call = "requested"
                return [Say(lines.call_requested(self.family)), FamilyChanged()]
            case Touch(zone="envelope"):
                return self._read_unread()
            case Blow() if self.birthday:
                name, self.birthday = self.birthday, None
                return [
                    Say(lines.birthday(name), urgent=True),
                    Push(TakePhotoCommand()),
                    FamilyChanged(),
                ]
            case _:
                return []

    def _read_unread(self) -> list[Effect]:
        message = self.unread
        if message is None:
            return []
        message.read = True
        return [
            Say(lines.message_intro(message.sender, message.text), urgent=True),
            FamilyChanged(),
            PromptChanged(),
        ]

    def _may_greet(self) -> bool:
        now = self._monotonic()
        if self._greeted_at is not None and now - self._greeted_at < GREETING_COOLDOWN_SECONDS:
            return False
        self._greeted_at = now
        return True
