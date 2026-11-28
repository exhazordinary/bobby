from typing import Self

from pydantic import BaseModel

from bobby.config import Settings
from bobby.services.tokens import client_token


class RtcJoin(BaseModel):
    app_id: str
    channel: str
    uid: str
    token: str

    @classmethod
    def issue(cls, settings: Settings, uid: str) -> Self:
        channel = settings.device_id
        certificate = settings.agora_app_certificate.get_secret_value()
        return cls(
            app_id=settings.agora_app_id,
            channel=channel,
            uid=uid,
            token=client_token(settings.agora_app_id, certificate, channel, uid),
        )
