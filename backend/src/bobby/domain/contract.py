from enum import StrEnum
from typing import Annotated, Literal

from pydantic import BaseModel, ConfigDict, Field

DeviceId = Annotated[str, Field(pattern=r"^[A-Za-z0-9._-]{1,64}$")]
Emote = Literal["happy", "sad", "sleepy", "worried", "love", "excited", "dizzy", "eating"]
Channel = Annotated[int, Field(ge=0, le=255)]


class Alert(StrEnum):
    OK = "ok"
    NUDGING = "nudging"
    AMBER = "amber"
    RED = "red"


class Mode(StrEnum):
    AWAKE = "awake"
    SLEEPING = "sleeping"


class WireModel(BaseModel):
    model_config = ConfigDict(
        extra="forbid", frozen=True, validate_by_name=True, serialize_by_alias=True
    )


class EventBase(WireModel):
    t: int | None = None


class Blow(EventBase):
    type: Literal["blow"]
    strength: float = Field(ge=0, le=1)


class Shake(EventBase):
    type: Literal["shake"]


class Tilt(EventBase):
    type: Literal["tilt"]


class FaceDown(EventBase):
    type: Literal["face_down"]


class FaceUp(EventBase):
    type: Literal["face_up"]


class Held(EventBase):
    type: Literal["held"]


class Touch(EventBase):
    type: Literal["touch"]
    zone: Literal["head", "body", "envelope", "cake"]


class Pir(EventBase):
    type: Literal["pir"]


class Light(EventBase):
    type: Literal["light"]
    state: Literal["on", "off"]


class Button(EventBase):
    type: Literal["button"]
    id: Literal["left", "right"]
    action: Literal["press", "hold"]


class PhotoTaken(EventBase):
    type: Literal["photo_taken"]


DeviceEvent = Annotated[
    Blow | Shake | Tilt | FaceDown | FaceUp | Held | Touch | Pir | Light | Button | PhotoTaken,
    Field(discriminator="type"),
]


class EmoteCommand(WireModel):
    type: Literal["emote"] = "emote"
    name: Emote


class LedsCommand(WireModel):
    type: Literal["leds"] = "leds"
    pattern: Literal["solid", "pulse", "off"]
    color: tuple[Channel, Channel, Channel] = (0, 0, 0)


class HapticCommand(WireModel):
    type: Literal["haptic"] = "haptic"
    pattern: Literal["BOUNCE", "PURR", "HEARTBEAT"]


class DeliverCommand(WireModel):
    type: Literal["deliver"] = "deliver"
    sender: str = Field(alias="from")


class IncomingCallCommand(WireModel):
    type: Literal["incoming_call"] = "incoming_call"
    sender: str = Field(alias="from")


class CallEndedCommand(WireModel):
    type: Literal["call_ended"] = "call_ended"


class BirthdayCommand(WireModel):
    type: Literal["birthday"] = "birthday"
    name: str


class TakePhotoCommand(WireModel):
    type: Literal["take_photo"] = "take_photo"


Command = Annotated[
    EmoteCommand
    | LedsCommand
    | HapticCommand
    | DeliverCommand
    | IncomingCallCommand
    | CallEndedCommand
    | BirthdayCommand
    | TakePhotoCommand,
    Field(discriminator="type"),
]


class Pending(WireModel):
    message: bool
    checkin: bool


class DeviceStatus(WireModel):
    alert: Alert
    mode: Mode
    pet_time: str = Field(pattern=r"^\d{2}:\d{2}$")
    pending: Pending


class SyncRequest(WireModel):
    device_id: DeviceId
    events: list[DeviceEvent] = Field(default_factory=list, max_length=100)


class SyncResponse(WireModel):
    commands: list[Command]
    status: DeviceStatus
