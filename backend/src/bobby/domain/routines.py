from collections.abc import Sequence
from dataclasses import dataclass
from datetime import date, datetime, time, timedelta
from enum import StrEnum

from bobby.domain import lines
from bobby.domain.contract import EmoteCommand
from bobby.domain.effects import Effect, FamilyChanged, PromptChanged, Push, Say
from bobby.domain.facts import Fact
from bobby.domain.persona import RoutineView

FOLLOW_UP_AFTER = timedelta(minutes=15)
WINDOW = timedelta(minutes=60)


class RoutineState(StrEnum):
    PENDING = "pending"
    DUE = "due"
    DONE = "done"
    MISSED = "missed"


@dataclass(frozen=True, slots=True)
class Routine:
    key: str
    label: str
    at: time
    reminder: str
    follow_up: str


@dataclass(slots=True)
class RoutineStatus:
    routine: Routine
    state: RoutineState = RoutineState.PENDING
    reminders: int = 0
    done_at: datetime | None = None


def default_routines(elder: str) -> tuple[Routine, ...]:
    return (
        Routine(
            "medicine",
            "morning medicine",
            time(9, 0),
            f"{elder}, it's time for your medicine. Tap Bobby after you take it.",
            f"{elder}, don't forget your medicine. Tap Bobby when it's done.",
        ),
        Routine(
            "water",
            "a glass of water",
            time(11, 0),
            f"{elder}, how about a glass of water? Tap Bobby after you drink.",
            f"{elder}, had your water yet? Give Bobby a tap.",
        ),
        Routine(
            "lunch",
            "lunch",
            time(13, 0),
            f"{elder}, it's lunchtime! Show Bobby what you're eating.",
            f"{elder}, have you eaten? Tap Bobby or show me your food.",
        ),
    )


class RoutineBook:
    def __init__(self, routines: Sequence[Routine], today: date, family: str) -> None:
        self._routines = tuple(sorted(routines, key=lambda r: r.at))
        self._family = family
        self._day = today
        self.statuses = [RoutineStatus(r) for r in self._routines]

    @property
    def any_due(self) -> bool:
        return any(s.state is RoutineState.DUE for s in self.statuses)

    def tick(self, now: datetime) -> list[Effect]:
        effects: list[Effect] = []
        if now.date() != self._day:
            self._day = now.date()
            self.statuses = [RoutineStatus(r) for r in self._routines]
            effects.append(FamilyChanged())
        for status in self.statuses:
            effects.extend(self._advance(status, now))
        if effects:
            effects.extend([FamilyChanged(), PromptChanged()])
        return effects

    def observe(self, fact: Fact) -> list[Effect]:
        if not fact.confirms:
            return []
        status = next((s for s in self.statuses if s.state is RoutineState.DUE), None)
        if status is None:
            return []
        status.state = RoutineState.DONE
        status.done_at = fact.at
        return [
            Say(lines.routine_done(status.routine.label, self._family)),
            Push(EmoteCommand(name="happy")),
            FamilyChanged(),
            PromptChanged(),
        ]

    def view(self) -> tuple[RoutineView, ...]:
        return tuple(
            RoutineView(
                key=s.routine.key,
                label=s.routine.label,
                due=f"{s.routine.at:%H:%M}",
                state=s.state.value,
            )
            for s in self.statuses
        )

    def _advance(self, status: RoutineStatus, now: datetime) -> list[Effect]:
        start = datetime.combine(self._day, status.routine.at)
        if status.state in (RoutineState.DONE, RoutineState.MISSED) or now < start:
            return []
        if now >= start + WINDOW:
            status.state = RoutineState.MISSED
            return [FamilyChanged()]
        if status.state is RoutineState.PENDING:
            status.state = RoutineState.DUE
            status.reminders = 1
            return [Say(status.routine.reminder)]
        if status.reminders == 1 and now >= start + FOLLOW_UP_AFTER:
            status.reminders = 2
            return [Say(status.routine.follow_up)]
        return []
