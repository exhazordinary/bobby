import asyncio
import logging
import time
from typing import Any

import httpx
from agora_agent.agentkit import (
    Agent,
    AresSTT,
    AsyncAgentSession,
    McpServerConfig,
    MiniMaxTTS,
    OpenAI,
    OpenAITTS,
    TurnDetectionDict,
    expires_in_hours,
    generate_convo_ai_token,
)
from agora_agent.core.api_error import ApiError
from agora_agent.core.domain import Area
from agora_agent.pool_client import AsyncAgora

from bobby.config import Settings
from bobby.domain import lines
from bobby.services.voice import VoiceError, VoiceSession

logger = logging.getLogger(__name__)

SAY_LIMIT_BYTES = 512
IDLE_TIMEOUT_SECONDS = 300
MCP_TIMEOUT_MS = 8000
MAX_HISTORY = 20
LIVE_STATES = frozenset({"STARTING", "RUNNING"})
AGORA_ERRORS = (ApiError, httpx.HTTPError, RuntimeError, ValueError)


def clip_utf8(text: str, limit: int) -> str:
    return text.encode()[:limit].decode(errors="ignore")


def system_messages(prompt: str) -> list[dict[str, Any]]:
    return [{"role": "system", "content": prompt}]


def describe(exc: BaseException) -> str:
    if isinstance(exc, ApiError):
        return f"agora {exc.status_code}: {exc.body}"
    return f"{type(exc).__name__}: {exc}"


class AgoraVoice:
    def __init__(self, settings: Settings) -> None:
        self._settings = settings
        self._client: AsyncAgora[Any] | None = None
        self._session: AsyncAgentSession | None = None
        self._lock = asyncio.Lock()

    @property
    def active(self) -> bool:
        return self._session is not None and self._session.status == "running"

    def client(self) -> AsyncAgora[Any]:
        settings = self._settings
        certificate = settings.agora_app_certificate.get_secret_value()
        if not (settings.agora_app_id and certificate):
            raise VoiceError("Agora credentials are not configured")
        if self._client is None:
            self._client = AsyncAgora(
                area=Area[settings.agora_area],
                app_id=settings.agora_app_id,
                app_certificate=certificate,
            )
        return self._client

    def require_session(self) -> AsyncAgentSession:
        if self._session is None or not self.active:
            raise VoiceError("no active voice session")
        return self._session

    def build_agent(self, prompt: str) -> Agent:
        settings = self._settings
        turn_detection: TurnDetectionDict = {"language": settings.language}
        return (
            Agent(
                client=self.client(),
                turn_detection=turn_detection,
                parameters={"data_channel": "datastream"},
            )
            .with_stt(AresSTT(keywords=self._keywords()))
            .with_llm(
                OpenAI(
                    model=settings.llm_model,
                    system_messages=system_messages(prompt),
                    greeting_message=lines.wake_greeting(settings.elder_name),
                    failure_message=lines.FAILURE,
                    max_history=MAX_HISTORY,
                    mcp_servers=self._mcp_servers(),
                )
            )
            .with_tts(self._tts())
            .with_tools()
        )

    async def start(self, channel: str, prompt: str) -> VoiceSession:
        async with self._lock:
            await self._stop_current()
            await self._stop_orphans(channel)
            settings = self._settings
            session = self.build_agent(prompt).create_async_session(
                channel=channel,
                agent_uid=settings.agent_rtc_uid,
                remote_uids=[settings.device_rtc_uid],
                name=f"bobby{time.time_ns()}",
                idle_timeout=IDLE_TIMEOUT_SECONDS,
                enable_string_uid=True,
                expires_in=expires_in_hours(24),
            )
            try:
                agent_id = await session.start()
            except AGORA_ERRORS as exc:
                raise VoiceError(f"agent start failed: {describe(exc)}") from exc
            if not agent_id:
                raise VoiceError("agent start returned no agent id")
            self._session = session
            logger.info("voice agent %s started in %s", agent_id, channel)
            return VoiceSession(agent_id=agent_id, channel=channel)

    async def stop(self) -> None:
        async with self._lock:
            await self._stop_current()

    async def say(self, text: str, urgent: bool = False) -> None:
        session = self.require_session()
        try:
            await session.say(
                clip_utf8(text, SAY_LIMIT_BYTES),
                priority="INTERRUPT" if urgent else "APPEND",
                interruptable=False,
            )
        except AGORA_ERRORS as exc:
            raise VoiceError(f"say failed: {describe(exc)}") from exc

    async def update_prompt(self, prompt: str) -> None:
        session = self.require_session()
        try:
            await session.update(
                {"llm": {"system_messages": [{"role": "system", "content": prompt}]}}
            )
        except AGORA_ERRORS as exc:
            raise VoiceError(f"prompt update failed: {describe(exc)}") from exc

    async def aclose(self) -> None:
        await self.stop()

    async def _stop_current(self) -> None:
        session, self._session = self._session, None
        if session is None or session.status != "running":
            return
        try:
            await session.stop()
        except AGORA_ERRORS as exc:
            logger.warning("stopping voice agent failed: %s", describe(exc))

    async def _stop_orphans(self, channel: str) -> None:
        client = self.client()
        token = generate_convo_ai_token(
            app_id=client.app_id,
            app_certificate=self._settings.agora_app_certificate.get_secret_value(),
            channel_name=channel,
            uid=0,
        )
        headers = {"Authorization": f"agora token={token}"}
        try:
            pager = await client.agents.list(
                client.app_id,
                channel=channel,
                request_options={"additional_headers": headers},
            )
            orphans = [
                item.agent_id
                async for item in pager
                if item.agent_id and item.status in LIVE_STATES
            ]
        except AGORA_ERRORS as exc:
            logger.warning("orphan lookup skipped: %s", describe(exc))
            return
        for agent_id in orphans:
            logger.info("stopping orphan agent %s in %s", agent_id, channel)
            try:
                await client.stop_agent(agent_id)
            except AGORA_ERRORS as exc:
                logger.warning("orphan %s not stopped: %s", agent_id, describe(exc))

    def _mcp_servers(self) -> list[McpServerConfig] | None:
        endpoint = self._settings.mcp_endpoint
        if endpoint is None:
            logger.warning("PUBLIC_URL is not https, Bobby's tools are disabled")
            return None
        token = self._settings.mcp_token.get_secret_value()
        return [
            McpServerConfig(
                name="bobbytools",
                endpoint=endpoint,
                headers={"Authorization": f"Bearer {token}"},
                timeout_ms=MCP_TIMEOUT_MS,
            )
        ]

    def _keywords(self) -> list[str]:
        settings = self._settings
        return ["Bobby", settings.elder_name, settings.family_name, "medicine", "photo"]

    def _tts(self) -> MiniMaxTTS | OpenAITTS:
        settings = self._settings
        if settings.tts_vendor == "openai":
            return OpenAITTS(voice=settings.tts_voice)
        return MiniMaxTTS(
            model="speech_2_8_turbo",
            voice_id=settings.tts_voice,
            language_boost=settings.tts_language_boost,
        )
