from typing import Literal

from fastapi import APIRouter
from pydantic import BaseModel

from bobby.api.deps import StateDep

router = APIRouter(tags=["health"])


class Health(BaseModel):
    status: Literal["ok"] = "ok"
    voice: bool
    pet_time: str


@router.get("/healthz")
async def healthz(state: StateDep) -> Health:
    return Health(voice=state.voice.active, pet_time=state.hub.clock.now().strftime("%H:%M"))
