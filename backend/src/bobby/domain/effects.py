from dataclasses import dataclass

from bobby.domain.contract import Command


@dataclass(frozen=True, slots=True)
class Say:
    text: str
    urgent: bool = False


@dataclass(frozen=True, slots=True)
class Push:
    command: Command


@dataclass(frozen=True, slots=True)
class FamilyChanged:
    pass


@dataclass(frozen=True, slots=True)
class PromptChanged:
    pass


Effect = Say | Push | FamilyChanged | PromptChanged
