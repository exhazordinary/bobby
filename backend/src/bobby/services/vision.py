import base64
import logging
import random
from typing import Any, Protocol

import httpx

from bobby.config import Settings
from bobby.domain.lines import PHOTO_COMMENTS

logger = logging.getLogger(__name__)

GEMINI_URL = "https://generativelanguage.googleapis.com/v1beta/models/{model}:generateContent"
TIMEOUT = httpx.Timeout(8.0, connect=3.0)
MAX_COMMENT_CHARS = 200


class PhotoCommenter(Protocol):
    async def comment(self, jpeg: bytes) -> str: ...


class ScriptedCommenter:
    def __init__(self, rng: random.Random | None = None) -> None:
        self._rng = rng or random.Random()

    async def comment(self, jpeg: bytes) -> str:
        return self._rng.choice(PHOTO_COMMENTS)


class GeminiCommenter:
    def __init__(
        self,
        *,
        api_key: str,
        model: str,
        elder: str,
        client: httpx.AsyncClient,
        fallback: PhotoCommenter,
    ) -> None:
        self._api_key = api_key
        self._url = GEMINI_URL.format(model=model)
        self._prompt = (
            f"You are Bobby, a cheerful little companion. {elder} just showed you this photo. "
            "Reply with one short, warm sentence in simple English, at most 20 words, reacting "
            "to what you see. No emojis. No medical advice."
        )
        self._client = client
        self._fallback = fallback

    async def comment(self, jpeg: bytes) -> str:
        try:
            response = await self._client.post(
                self._url,
                headers={"x-goog-api-key": self._api_key},
                json=self._request(jpeg),
                timeout=TIMEOUT,
            )
            response.raise_for_status()
            text = extract_text(response.json())
        except (httpx.HTTPError, ValueError) as exc:
            logger.warning("vision failed, using a scripted comment: %s", exc)
            return await self._fallback.comment(jpeg)
        if not text:
            logger.warning("vision returned no text, using a scripted comment")
            return await self._fallback.comment(jpeg)
        return text[:MAX_COMMENT_CHARS]

    def _request(self, jpeg: bytes) -> dict[str, Any]:
        return {
            "contents": [
                {
                    "parts": [
                        {
                            "inline_data": {
                                "mime_type": "image/jpeg",
                                "data": base64.b64encode(jpeg).decode(),
                            }
                        },
                        {"text": self._prompt},
                    ]
                }
            ],
            "generationConfig": {"maxOutputTokens": 60, "temperature": 0.8},
        }


def extract_text(payload: object) -> str:
    if not isinstance(payload, dict):
        return ""
    candidates = payload.get("candidates")
    if not isinstance(candidates, list) or not candidates:
        return ""
    first = candidates[0]
    content = first.get("content") if isinstance(first, dict) else None
    parts = content.get("parts") if isinstance(content, dict) else None
    if not isinstance(parts, list):
        return ""
    texts = [p["text"] for p in parts if isinstance(p, dict) and isinstance(p.get("text"), str)]
    return " ".join(texts).strip()


def build_commenter(settings: Settings, client: httpx.AsyncClient) -> PhotoCommenter:
    fallback = ScriptedCommenter()
    if settings.gemini_api_key is None or not settings.gemini_api_key.get_secret_value():
        return fallback
    return GeminiCommenter(
        api_key=settings.gemini_api_key.get_secret_value(),
        model=settings.gemini_model,
        elder=settings.elder_name,
        client=client,
        fallback=fallback,
    )
