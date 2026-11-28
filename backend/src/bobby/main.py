import asyncio
import contextlib
import logging
from collections.abc import AsyncIterator
from datetime import date, datetime

import httpx
from fastapi import FastAPI, Request, status
from fastapi.responses import JSONResponse

from bobby.api import dev, device, family, health
from bobby.config import Settings
from bobby.domain.clock import BobbyClock
from bobby.domain.persona import compose
from bobby.logs import install_redaction
from bobby.services.agora_voice import AgoraVoice
from bobby.services.family_bus import FamilyBus
from bobby.services.hub import Hub, UnknownDeviceError
from bobby.services.runner import EffectRunner
from bobby.services.vision import PhotoCommenter, build_commenter
from bobby.services.voice import VoiceError, VoicePort
from bobby.state import AppState
from bobby.tools import build_mcp, mcp_asgi_app

logger = logging.getLogger(__name__)

TICK_SECONDS = 1.0


def error_response(status_code: int, code: str, message: str) -> JSONResponse:
    return JSONResponse({"error": {"code": code, "message": message}}, status_code=status_code)


async def unknown_device_handler(_: Request, exc: Exception) -> JSONResponse:
    return error_response(status.HTTP_404_NOT_FOUND, "DEVICE_NOT_FOUND", f"unknown device {exc}")


async def voice_error_handler(_: Request, exc: Exception) -> JSONResponse:
    logger.error("voice unavailable: %s", exc)
    return error_response(
        status.HTTP_503_SERVICE_UNAVAILABLE, "VOICE_UNAVAILABLE", "Bobby's voice is unavailable"
    )


def build_state(
    settings: Settings,
    voice: VoicePort,
    clock: BobbyClock | None,
    commenter: PhotoCommenter | None,
) -> AppState:
    clock = clock or BobbyClock(
        datetime.combine(date.today(), settings.clock_start), speed=settings.clock_speed
    )
    hub = Hub(settings, clock)
    bus = FamilyBus()
    runner = EffectRunner(
        hub.outbox,
        voice,
        bus,
        snapshot=lambda: hub.snapshot(voice=voice.active).model_dump(mode="json"),
        prompt=lambda: compose(hub.care_view()),
    )
    http = httpx.AsyncClient()
    return AppState(
        settings=settings,
        hub=hub,
        voice=voice,
        bus=bus,
        runner=runner,
        mcp=build_mcp(hub),
        http=http,
        commenter=commenter or build_commenter(settings, http),
    )


async def tick_forever(state: AppState) -> None:
    while True:
        try:
            state.hub.tick()
            await state.runner.flush_prompt()
        except Exception:
            logger.exception("care tick failed")
        await asyncio.sleep(TICK_SECONDS)


@contextlib.asynccontextmanager
async def lifespan(app: FastAPI) -> AsyncIterator[None]:
    state: AppState = app.state.bobby
    async with state.mcp.session_manager.run():
        tasks = [
            asyncio.create_task(state.runner.run(), name="effects"),
            asyncio.create_task(tick_forever(state), name="care-ticker"),
        ]
        try:
            yield
        finally:
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks, return_exceptions=True)
            await state.voice.aclose()
            await state.http.aclose()


def create_app(
    settings: Settings | None = None,
    *,
    voice: VoicePort | None = None,
    clock: BobbyClock | None = None,
    commenter: PhotoCommenter | None = None,
) -> FastAPI:
    settings = settings or Settings()
    install_redaction(
        [settings.family_token.get_secret_value(), settings.mcp_token.get_secret_value()]
    )
    app = FastAPI(title="Bobby", version="0.1.0", lifespan=lifespan)
    state = build_state(settings, voice or AgoraVoice(settings), clock, commenter)
    app.state.bobby = state
    app.add_exception_handler(UnknownDeviceError, unknown_device_handler)
    app.add_exception_handler(VoiceError, voice_error_handler)
    app.include_router(health.router)
    app.include_router(device.router)
    app.include_router(family.router)
    app.include_router(family.socket_router)
    if settings.dev_mode:
        app.include_router(dev.router)
    app.mount("/", mcp_asgi_app(state.mcp, settings))
    return app
