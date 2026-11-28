import logging
from importlib.resources import files
from typing import Annotated

from fastapi import (
    APIRouter,
    BackgroundTasks,
    Depends,
    HTTPException,
    WebSocket,
    WebSocketDisconnect,
    WebSocketException,
    status,
)
from fastapi.responses import HTMLResponse, Response
from pydantic import BaseModel, StringConstraints

from bobby.api.deps import StateDep, family_token_ok, require_family_token
from bobby.api.schemas import RtcJoin
from bobby.domain.persona import compose
from bobby.services.snapshot import MessageItem
from bobby.services.voice import VoiceError
from bobby.state import AppState

logger = logging.getLogger(__name__)

PAGE = files("bobby").joinpath("static", "family.html")
PAGE_HEADERS = {"Cache-Control": "no-store", "Referrer-Policy": "no-referrer"}

router = APIRouter(
    prefix="/family/{token}", tags=["family"], dependencies=[Depends(require_family_token)]
)
socket_router = APIRouter(tags=["family"])

MessageText = Annotated[str, StringConstraints(strip_whitespace=True, min_length=1, max_length=200)]
Name = Annotated[str, StringConstraints(strip_whitespace=True, min_length=1, max_length=40)]


class MessageIn(BaseModel):
    text: MessageText


class BirthdayIn(BaseModel):
    name: Name


async def restart_voice(state: AppState) -> None:
    try:
        await state.voice.start(state.settings.device_id, compose(state.hub.care_view()))
    except VoiceError:
        logger.exception("could not restart Bobby's voice after the call")


@router.get("", response_class=HTMLResponse)
async def page() -> HTMLResponse:
    return HTMLResponse(PAGE.read_text(encoding="utf-8"), headers=PAGE_HEADERS)


@router.post("/message", status_code=status.HTTP_202_ACCEPTED)
async def send_message(body: MessageIn, state: StateDep) -> MessageItem:
    return state.hub.message_elder(body.text).item()


@router.post("/call/start")
async def start_call(state: StateDep) -> RtcJoin:
    await state.voice.stop()
    state.hub.call_started()
    return RtcJoin.issue(state.settings, state.settings.family_rtc_uid)


@router.post("/call/end", status_code=status.HTTP_204_NO_CONTENT)
async def end_call(state: StateDep, background: BackgroundTasks) -> None:
    state.hub.call_ended()
    background.add_task(restart_voice, state)


@router.get("/photos/{photo_id}")
async def photo(photo_id: str, state: StateDep) -> Response:
    found = state.hub.photo(photo_id)
    if found is None:
        raise HTTPException(status.HTTP_404_NOT_FOUND, "photo not found")
    return Response(
        found.jpeg, media_type="image/jpeg", headers={"Cache-Control": "private, max-age=3600"}
    )


@router.post("/birthday", status_code=status.HTTP_202_ACCEPTED)
async def birthday(body: BirthdayIn, state: StateDep) -> None:
    state.hub.start_birthday(body.name)


@socket_router.websocket("/family/{token}/ws")
async def family_socket(websocket: WebSocket, token: str, state: StateDep) -> None:
    if not family_token_ok(state, token):
        raise WebSocketException(code=status.WS_1008_POLICY_VIOLATION)
    snapshot = state.hub.snapshot(voice=state.voice.active).model_dump(mode="json")
    await state.bus.connect(websocket, snapshot)
    try:
        while True:
            await websocket.receive_text()
    except WebSocketDisconnect:
        pass
    finally:
        state.bus.disconnect(websocket)
