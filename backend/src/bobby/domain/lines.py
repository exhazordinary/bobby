def nudge(elder: str) -> str:
    return f"{elder}? Are you there? Bobby misses you. Give me a little tap?"


def worried(elder: str) -> str:
    return f"{elder}, Bobby is a bit worried. I've let the family know."


def relief(elder: str) -> str:
    return f"Yay, there you are, {elder}! Bobby feels much better now."


def greeting(elder: str) -> str:
    return f"Hi {elder}!"


def wake_greeting(elder: str) -> str:
    return f"Hi {elder}! Bobby is awake. How are you feeling today?"


def im_okay(elder: str, family: str) -> str:
    return f"Okay! Bobby will tell {family} that {elder} is doing fine."


def call_requested(family: str) -> str:
    return f"Okay, Bobby is calling {family} now. Hang on!"


def message_intro(sender: str, text: str) -> str:
    return f"A letter from {sender}! {sender} says: {text}"


def birthday(name: str) -> str:
    return (
        f"Happy birthday, {name}! All the candles are out. Bobby is taking a photo for the family."
    )


def routine_done(label: str, family: str) -> str:
    return f"Well done! Bobby will let {family} know: {label}, done."


FAILURE = "Oops, Bobby got a bit dizzy. Could you say that again?"

PHOTO_COMMENTS = (
    "Wow, that looks lovely! Bobby is sending it to the family.",
    "That looks delicious! Bobby will share it with the family.",
    "How nice! The family is going to love this one.",
)
