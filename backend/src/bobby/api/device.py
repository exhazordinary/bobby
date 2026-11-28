from datetime import UTC, datetime
from typing import Literal

from fastapi import APIRouter, Depends, status
from pydantic import BaseModel, ConfigDict

from bobby.api.deps import StateDep, require_device_key
from bobby.domain.contract import DeviceId, SyncRequest, SyncResponse
from bobby.domain.persona import compose
from bobby.services.tokens import client_token, whip_credentials

router = APIRouter(tags=["device"], dependencies=[Depends(require_device_key)])


class SessionStartRequest(BaseModel):
    model_config = ConfigDict(extra="ignore")

    device_id: DeviceId


class SessionStopRequest(BaseModel):
    model_config = ConfigDict(extra="ignore")

    device_id: DeviceId
    conversation_id: str | None = None
    reason: Literal["user_requested", "device_hangup", "timeout", "error"] = "user_requested"


class RtcCredentials(BaseModel):
    app_id: str
    channel: str
    uid: str
    token: str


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
    rtc: RtcCredentials
    whip: WhipEndpoint


class SessionStartResponse(BaseModel):
    data: Conversation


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
            rtc=RtcCredentials(
                app_id=settings.agora_app_id,
                channel=channel,
                uid=uid,
                token=client_token(settings.agora_app_id, certificate, channel, uid),
            ),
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
