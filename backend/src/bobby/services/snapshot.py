from datetime import datetime
from typing import Literal

from pydantic import BaseModel

from bobby.domain.contract import Alert
from bobby.domain.facts import Fact

CallState = Literal["idle", "requested", "active"]


class FactItem(BaseModel):
    kind: str
    source: str
    at: str

    @classmethod
    def of(cls, fact: Fact) -> "FactItem":
        return cls(kind=fact.kind.value, source=fact.source, at=f"{fact.at:%H:%M}")


class RoutineItem(BaseModel):
    key: str
    label: str
    due: str
    state: str
    done_at: str | None = None


class MessageItem(BaseModel):
    id: str
    direction: Literal["to_elder", "to_family"]
    sender: str
    text: str
    at: str
    read: bool


class PhotoItem(BaseModel):
    id: str
    at: str
    caption: str | None


class FamilySnapshot(BaseModel):
    elder: str
    family: str
    pet_time: str
    alert: Alert
    alert_reason: str
    asleep: bool
    last_fact: FactItem | None
    facts: list[FactItem]
    routines: list[RoutineItem] = []
    messages: list[MessageItem] = []
    photos: list[PhotoItem] = []
    call: CallState = "idle"
    birthday: str | None = None
    voice: bool = False


def alert_reason(alert: Alert, elder: str, quiet_since: datetime) -> str:
    since = f"{quiet_since:%H:%M}"
    return {
        Alert.OK: "All good",
        Alert.NUDGING: f"Quiet since {since}. Bobby is checking on {elder}",
        Alert.AMBER: f"No response from {elder} since {since}",
        Alert.RED: f"No response from {elder} for a long time (since {since})",
    }[alert]
