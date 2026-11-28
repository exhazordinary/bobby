from dataclasses import dataclass
from datetime import datetime, time, timedelta

from bobby.domain import lines
from bobby.domain.contract import Alert, EmoteCommand, HapticCommand
from bobby.domain.effects import Effect, FamilyChanged, PromptChanged, Push, Say
from bobby.domain.facts import SLEEP_KINDS, Fact


@dataclass(frozen=True, slots=True)
class CarePolicy:
    quiet_after: timedelta = timedelta(hours=3)
    amber_after: timedelta = timedelta(minutes=30)
    red_after: timedelta = timedelta(minutes=90)
    day_start: time = time(7, 0)
    day_end: time = time(22, 0)
    late_wake: time = time(9, 0)


class CareEngine:
    def __init__(self, now: datetime, elder: str, policy: CarePolicy | None = None) -> None:
        self.policy = policy or CarePolicy()
        self.elder = elder
        self.alert = Alert.OK
        self.alert_since: datetime | None = None
        self.asleep = False
        self.last_activity = now
        self.last_fact: Fact | None = None
        self._nudged_at: datetime | None = None

    def observe(self, fact: Fact) -> list[Effect]:
        self.last_fact = fact
        self.last_activity = fact.at
        self.asleep = fact.kind in SLEEP_KINDS
        if self.alert is Alert.OK:
            return []
        self._set_alert(Alert.OK, None)
        self._nudged_at = None
        return [
            Say(lines.relief(self.elder)),
            Push(EmoteCommand(name="happy")),
            FamilyChanged(),
            PromptChanged(),
        ]

    def tick(self, now: datetime) -> list[Effect]:
        match self.alert:
            case Alert.OK if self._quiet_too_long(now):
                self._set_alert(Alert.NUDGING, now)
                self._nudged_at = now
                return [
                    Say(lines.nudge(self.elder)),
                    Push(EmoteCommand(name="worried")),
                    Push(HapticCommand(pattern="HEARTBEAT")),
                    FamilyChanged(),
                    PromptChanged(),
                ]
            case Alert.NUDGING if self._since_nudge(now) >= self.policy.amber_after:
                self._set_alert(Alert.AMBER, now)
                return [Say(lines.worried(self.elder)), FamilyChanged(), PromptChanged()]
            case Alert.AMBER if self._since_nudge(now) >= self.policy.red_after:
                self._set_alert(Alert.RED, now)
                return [FamilyChanged(), PromptChanged()]
            case _:
                return []

    def _quiet_too_long(self, now: datetime) -> bool:
        policy = self.policy
        if not policy.day_start <= now.time() < policy.day_end:
            return False
        if self.asleep and now.time() < policy.late_wake:
            return False
        quiet_since = max(self.last_activity, datetime.combine(now.date(), policy.day_start))
        return now - quiet_since >= policy.quiet_after

    def _since_nudge(self, now: datetime) -> timedelta:
        return now - (self._nudged_at or now)

    def _set_alert(self, alert: Alert, since: datetime | None) -> None:
        self.alert = alert
        self.alert_since = since
