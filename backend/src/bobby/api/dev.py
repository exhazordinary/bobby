from datetime import time, timedelta
from typing import Self

from fastapi import APIRouter, Depends, status
from pydantic import BaseModel, Field, model_validator

from bobby.api.deps import StateDep, require_family_token
from bobby.api.schemas import RtcJoin
from bobby.domain.effects import FamilyChanged, PromptChanged
from bobby.domain.persona import compose

router = APIRouter(
    prefix="/family/{token}/dev", tags=["dev"], dependencies=[Depends(require_family_token)]
)


class ClockChange(BaseModel):
    jump_minutes: int | None = Field(default=None, ge=1, le=24 * 60)
    set_to: time | None = None

    @model_validator(mode="after")
    def exactly_one(self) -> Self:
        if (self.jump_minutes is None) == (self.set_to is None):
            raise ValueError("give exactly one of jump_minutes or set_to")
        return self


class ClockState(BaseModel):
    pet_time: str


@router.post("/clock")
async def change_clock(change: ClockChange, state: StateDep) -> ClockState:
    hub = state.hub
    if change.jump_minutes is not None:
        hub.clock.jump(timedelta(minutes=change.jump_minutes))
    elif change.set_to is not None:
        hub.clock.set_time(change.set_to)
    hub.tick()
    hub.dispatch([FamilyChanged(), PromptChanged()])
    return ClockState(pet_time=hub.clock.now().strftime("%H:%M"))


@router.post("/reset", status_code=status.HTTP_204_NO_CONTENT)
async def reset(state: StateDep) -> None:
    state.hub.reset()


@router.post("/bobby")
async def be_bobby(state: StateDep) -> RtcJoin:
    settings = state.settings
    await state.voice.start(settings.device_id, compose(state.hub.care_view()))
    return RtcJoin.issue(settings, settings.device_rtc_uid)
