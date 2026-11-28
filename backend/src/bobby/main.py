from datetime import date, datetime

from fastapi import FastAPI, Request, status
from fastapi.responses import JSONResponse

from bobby.api import device, health
from bobby.config import Settings
from bobby.domain.clock import BobbyClock
from bobby.services.hub import Hub, UnknownDeviceError
from bobby.state import AppState


def error_response(status_code: int, code: str, message: str) -> JSONResponse:
    return JSONResponse({"error": {"code": code, "message": message}}, status_code=status_code)


async def unknown_device_handler(_: Request, exc: Exception) -> JSONResponse:
    return error_response(status.HTTP_404_NOT_FOUND, "DEVICE_NOT_FOUND", f"unknown device {exc}")


def build_state(settings: Settings) -> AppState:
    clock = BobbyClock(
        datetime.combine(date.today(), settings.clock_start), speed=settings.clock_speed
    )
    return AppState(settings=settings, hub=Hub(settings, clock))


def create_app(settings: Settings | None = None) -> FastAPI:
    settings = settings or Settings()
    app = FastAPI(title="Bobby", version="0.1.0")
    app.state.bobby = build_state(settings)
    app.add_exception_handler(UnknownDeviceError, unknown_device_handler)
    app.include_router(health.router)
    app.include_router(device.router)
    return app
