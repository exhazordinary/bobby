from fastapi import FastAPI

from bobby.api import health
from bobby.config import Settings


def create_app(settings: Settings | None = None) -> FastAPI:
    settings = settings or Settings()
    app = FastAPI(title="Bobby", version="0.1.0")
    app.state.settings = settings
    app.include_router(health.router)
    return app
