import asyncio
import logging
from datetime import UTC, datetime
from typing import Annotated, Literal

from fastapi import APIRouter, BackgroundTasks, Depends, Header, HTTPException, Request, status
from pydantic import BaseModel, ConfigDict

from bobby.api.deps import StateDep, require_device_key
from bobby.api.schemas import RtcJoin
from bobby.domain.contract import DeviceId, SyncRequest, SyncResponse
from bobby.domain.persona import compose
from bobby.services.imaging import upright
from bobby.services.tokens import whip_credentials
from bobby.state import AppState

logger = logging.getLogger(__name__)

MAX_PHOTO_BYTES = 2 * 1024 * 1024
JPEG_MAGIC = b"\xff\xd8\xff"

router = APIRouter(tags=["device"], dependencies=[Depends(require_device_key)])


class SessionStartRequest(BaseModel):
    model_config = ConfigDict(extra="ignore")

    device_id: DeviceId


class SessionStopRequest(BaseModel):
    model_config = ConfigDict(extra="ignore")

    device_id: DeviceId
    conversation_id: str | None = None
    reason: Literal["user_requested", "device_hangup", "timeout", "error"] = "user_requested"


class WhipEndpoint(BaseModel):
    url: str
    token: str


class Conversation(BaseModel):
    conversation_id: str
    agent_id: str
    agent_uid: str
    local_uid: str
    channel: str
    device_id: str
    status: Literal["started"] = "started"
    rtc: RtcJoin
    whip: WhipEndpoint


class SessionStartResponse(BaseModel):
    data: Conversation


class PhotoCreated(BaseModel):
    id: str


async def read_capped(request: Request, limit: int) -> bytes:
    declared = request.headers.get("content-length")
    if declared is not None and declared.isdigit() and int(declared) > limit:
        raise HTTPException(status.HTTP_413_CONTENT_TOO_LARGE, "photo too large")
    body = bytearray()
    async for chunk in request.stream():
        body.extend(chunk)
        if len(body) > limit:
            raise HTTPException(status.HTTP_413_CONTENT_TOO_LARGE, "photo too large")
    return bytes(body)


async def caption_photo(state: AppState, photo_id: str, jpeg: bytes) -> None:
    caption = await state.commenter.comment(jpeg)
    state.hub.caption_photo(photo_id, caption)


@router.post("/session/start", status_code=status.HTTP_201_CREATED)
async def start_session(request: SessionStartRequest, state: StateDep) -> SessionStartResponse:
    settings, hub = state.settings, state.hub
    hub.ensure_device(request.device_id)
    channel = request.device_id
    session = await state.voice.start(channel, compose(hub.care_view()))
    certificate = settings.agora_app_certificate.get_secret_value()
    uid = settings.device_rtc_uid
    whip = whip_credentials(
        base_url=settings.whip_base_url,
        app_id=settings.agora_app_id,
        certificate=certificate,
        channel=channel,
        uid=uid,
        now=datetime.now(UTC),
    )
    return SessionStartResponse(
        data=Conversation(
            conversation_id=session.agent_id,
            agent_id=session.agent_id,
            agent_uid=settings.agent_rtc_uid,
            local_uid=uid,
            channel=channel,
            device_id=request.device_id,
            rtc=RtcJoin.issue(settings, uid),
            whip=WhipEndpoint(url=whip.url, token=whip.token),
        )
    )


@router.post("/session/stop", status_code=status.HTTP_204_NO_CONTENT)
async def stop_session(request: SessionStopRequest, state: StateDep) -> None:
    state.hub.ensure_device(request.device_id)
    await state.voice.stop()


@router.post("/device/sync")
async def sync(request: SyncRequest, state: StateDep) -> SyncResponse:
    hub = state.hub
    hub.ensure_device(request.device_id)
    hub.ingest(request.events)
    return SyncResponse(commands=hub.drain(), status=hub.status())


@router.post("/device/photo", status_code=status.HTTP_201_CREATED)
async def upload_photo(
    request: Request,
    state: StateDep,
    background: BackgroundTasks,
    x_device_id: Annotated[str, Header()],
    content_type: Annotated[str, Header()],
) -> PhotoCreated:
    state.hub.ensure_device(x_device_id)
    if content_type.split(";")[0].strip().lower() != "image/jpeg":
        raise HTTPException(status.HTTP_415_UNSUPPORTED_MEDIA_TYPE, "send image/jpeg")
    jpeg = await read_capped(request, MAX_PHOTO_BYTES)
    if not jpeg.startswith(JPEG_MAGIC):
        raise HTTPException(status.HTTP_422_UNPROCESSABLE_CONTENT, "body is not a JPEG")
    jpeg = await asyncio.to_thread(upright, jpeg, state.settings.photo_rotate_ccw)
    photo = state.hub.add_photo(jpeg)
    background.add_task(caption_photo, state, photo.id, jpeg)
    return PhotoCreated(id=photo.id)
