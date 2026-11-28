from datetime import time
from typing import Annotated, Literal
from urllib.parse import urlsplit

from agora_agent.agentkit import TurnDetectionLanguage
from pydantic import Field, SecretStr
from pydantic_settings import BaseSettings, SettingsConfigDict

ManagedLlm = Literal["gpt-4.1-mini", "gpt-4o-mini", "gpt-5-mini", "gpt-5-nano"]
RtcUid = Annotated[str, Field(pattern=r"^[1-9][0-9]{0,9}$")]


class Settings(BaseSettings):
    model_config = SettingsConfigDict(env_file=".env", env_file_encoding="utf-8", extra="ignore")

    api_key: SecretStr = Field(min_length=12)
    family_token: SecretStr = Field(min_length=16)
    mcp_token: SecretStr = Field(min_length=16)
    public_url: str = "http://localhost:8000"
    dev_mode: bool = False

    agora_app_id: str = ""
    agora_app_certificate: SecretStr = SecretStr("")
    agora_area: Literal["US", "EU", "AP"] = "AP"
    whip_base_url: str = "https://ap-webrtc-whip.ap.sd-rtn.com"

    device_id: str = Field(default="bobby-01", pattern=r"^[A-Za-z0-9._-]{1,64}$")
    device_rtc_uid: RtcUid = "1001"
    agent_rtc_uid: RtcUid = "9000"
    family_rtc_uid: RtcUid = "2001"

    language: TurnDetectionLanguage = "en-US"
    llm_model: ManagedLlm = "gpt-4.1-mini"
    tts_vendor: Literal["minimax", "openai"] = "minimax"
    tts_voice: str = "English_captivating_female1"
    tts_language_boost: str | None = None

    photo_rotate_ccw: int = Field(default=90, ge=0, le=270, multiple_of=90)

    elder_name: str = "Atuk"
    family_name: str = "Aisyah"

    clock_speed: float = Field(default=60.0, gt=0)
    clock_start: time = time(8, 0)

    gemini_api_key: SecretStr | None = None
    gemini_model: str = "gemini-2.5-flash"

    @property
    def public_host(self) -> str:
        return urlsplit(self.public_url).netloc

    @property
    def mcp_endpoint(self) -> str | None:
        if urlsplit(self.public_url).scheme != "https":
            return None
        return f"{self.public_url.rstrip('/')}/mcp"
