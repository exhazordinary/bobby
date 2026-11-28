from dataclasses import dataclass
from datetime import datetime, timedelta
from urllib.parse import quote, urlencode

import jwt
from agora_agent.agentkit import expires_in_hours, generate_client_token

WHIP_TOKEN_TTL = timedelta(hours=1)


@dataclass(frozen=True, slots=True)
class WhipCredentials:
    url: str
    token: str


def whip_credentials(
    *,
    base_url: str,
    app_id: str,
    certificate: str,
    channel: str,
    uid: str,
    now: datetime,
    ttl: timedelta = WHIP_TOKEN_TTL,
) -> WhipCredentials:
    payload = {
        "version": "1.0",
        "appID": app_id,
        "streamID": channel,
        "exp": int((now + ttl).timestamp()),
        "action": "pub",
        "enableSubAuth": True,
    }
    query = urlencode({"stringuid": uid, "duplex": "true"})
    return WhipCredentials(
        url=f"{base_url.rstrip('/')}/pub/{quote(channel, safe='')}?{query}",
        token=jwt.encode(payload, certificate, algorithm="HS256"),
    )


def client_token(app_id: str, certificate: str, channel: str, uid: str) -> str:
    return generate_client_token(
        app_id, certificate, channel, uid, token_expire=expires_in_hours(24)
    )
