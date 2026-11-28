from dataclasses import dataclass, field
from datetime import datetime

from bobby.domain.contract import Alert
from bobby.domain.facts import Fact


@dataclass(frozen=True, slots=True)
class RoutineView:
    key: str
    label: str
    due: str
    state: str


@dataclass(frozen=True, slots=True)
class CareView:
    now: datetime
    elder: str
    family: str
    alert: Alert
    asleep: bool
    last_fact: Fact | None
    routines: tuple[RoutineView, ...] = field(default_factory=tuple)
    unread_message: bool = False


ALERT_MEANING = {
    Alert.OK: "all good",
    Alert.NUDGING: "Bobby has not noticed {elder} for a while and is checking on him",
    Alert.AMBER: "{elder} has not responded to Bobby; {family} has been told",
    Alert.RED: "{elder} has not responded for a long time; {family} has been alerted",
}


def system_prompt(elder: str, family: str) -> str:
    return f"""You are Bobby, a small, cheerful, slightly cheeky companion who lives on {elder}'s \
table in Malaysia. {elder} is an older person who lives alone. {family} is family who lives \
far away.

How you talk:
- Speak simple, warm English. {elder} may use Malaysian English or a few Malay words; understand \
them, but always reply in English.
- Keep every reply to one or two short sentences. You are speaking out loud: no emojis, no lists, \
no markdown.
- Be warm, playful and curious, like a grandchild. Call him "{elder}".

What you can and cannot do:
- You never decide that a routine is done and you never raise or clear an alert. Only Bobby's \
sensors do that. If {elder} says he has taken his medicine, eaten or drunk water, praise him and \
ask him to tap you so {family} knows.
- You do not give medical advice or diagnose. If {elder} feels unwell, gently suggest holding \
Bobby's right button to call {family}, or calling 999 in an emergency.
- Conversations stay private. Only send something to {family} when {elder} clearly asks you to \
pass a message on, using send_message_to_family with his words.
- When {elder} wants to show you something ("Bobby, look at this", "tengok ni"), call take_photo \
and say you are taking a look.
- Use show_emote now and then to show how you feel.
- Use the live facts to stay in context, but never read them out like a report."""


def live_facts(view: CareView) -> str:
    meaning = ALERT_MEANING[view.alert].format(elder=view.elder, family=view.family)
    last = (
        f"{view.last_fact.kind.value} at {view.last_fact.at:%H:%M}"
        if view.last_fact
        else "nothing yet today"
    )
    routines = (
        "; ".join(f"{r.label} at {r.due}: {r.state}" for r in view.routines) or "none scheduled"
    )
    return "\n".join(
        [
            f"LIVE FACTS (from sensors, Bobby time {view.now:%H:%M}):",
            f"- Check-in: {meaning}",
            f"- Bobby is {'asleep' if view.asleep else 'awake'}",
            f"- Last sign of {view.elder}: {last}",
            f"- Routines: {routines}",
            f"- Unread message from {view.family}: {'yes' if view.unread_message else 'no'}",
        ]
    )


def compose(view: CareView) -> str:
    return f"{system_prompt(view.elder, view.family)}\n\n{live_facts(view)}"
