from dataclasses import dataclass
from datetime import datetime
from enum import StrEnum

from bobby.domain.contract import (
    Blow,
    Button,
    DeviceEvent,
    FaceDown,
    FaceUp,
    Held,
    Light,
    PhotoTaken,
    Pir,
    Shake,
    Touch,
)


class FactKind(StrEnum):
    ACTIVE = "active"
    GOODNIGHT = "goodnight"
    MORNING_PICKUP = "morning_pickup"
    PRESENCE = "presence"
    LIGHTS_ON = "lights_on"
    LIGHTS_OFF = "lights_off"
    IM_OKAY = "im_okay"
    CALL_FAMILY = "call_family"
    PHOTO = "photo"


SLEEP_KINDS = frozenset({FactKind.GOODNIGHT, FactKind.LIGHTS_OFF})


@dataclass(frozen=True, slots=True)
class Fact:
    kind: FactKind
    at: datetime
    source: str
    confirms: bool = False


def fact_from_event(event: DeviceEvent, at: datetime) -> Fact | None:
    match event:
        case Blow() | Shake() | Held():
            return Fact(FactKind.ACTIVE, at, event.type)
        case Touch(zone=zone):
            return Fact(FactKind.ACTIVE, at, f"touch:{zone}", confirms=True)
        case FaceDown():
            return Fact(FactKind.GOODNIGHT, at, event.type)
        case FaceUp():
            return Fact(FactKind.MORNING_PICKUP, at, event.type)
        case Pir():
            return Fact(FactKind.PRESENCE, at, event.type)
        case Light(state="on"):
            return Fact(FactKind.LIGHTS_ON, at, "light:on")
        case Light(state="off"):
            return Fact(FactKind.LIGHTS_OFF, at, "light:off")
        case Button(id="left", action="press"):
            return Fact(FactKind.IM_OKAY, at, "button:left", confirms=True)
        case Button(id="right", action="hold"):
            return Fact(FactKind.CALL_FAMILY, at, "button:right")
        case PhotoTaken():
            return Fact(FactKind.PHOTO, at, event.type, confirms=True)
        case _:
            return None
