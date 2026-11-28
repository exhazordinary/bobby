from secrets import compare_digest
from typing import Annotated, cast

from fastapi import Depends, HTTPException, status
from fastapi.security import APIKeyHeader
from starlette.requests import HTTPConnection

from bobby.state import AppState

device_key_header = APIKeyHeader(name="X-Device-Key", auto_error=False)


def get_state(connection: HTTPConnection) -> AppState:
    return cast(AppState, connection.app.state.bobby)


StateDep = Annotated[AppState, Depends(get_state)]


def require_device_key(
    state: StateDep, key: Annotated[str | None, Depends(device_key_header)]
) -> None:
    expected = state.settings.api_key.get_secret_value()
    if key is None or not compare_digest(key.encode(), expected.encode()):
        raise HTTPException(status.HTTP_401_UNAUTHORIZED, "invalid device key")


def family_token_ok(state: AppState, token: str) -> bool:
    expected = state.settings.family_token.get_secret_value()
    return compare_digest(token.encode(), expected.encode())


def require_family_token(token: str, state: StateDep) -> None:
    if not family_token_ok(state, token):
        raise HTTPException(status.HTTP_404_NOT_FOUND, "not found")
