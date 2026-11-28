import logging
from collections.abc import Iterable

REDACTED = "[redacted]"
REDACTED_LOGGERS = ("uvicorn.access", "uvicorn.error")


class RedactSecrets(logging.Filter):
    def __init__(self, secrets: Iterable[str]) -> None:
        super().__init__()
        self._secrets = tuple(s for s in secrets if s)

    def redact(self, value: str) -> str:
        for secret in self._secrets:
            value = value.replace(secret, REDACTED)
        return value

    def filter(self, record: logging.LogRecord) -> bool:
        if isinstance(record.msg, str):
            record.msg = self.redact(record.msg)
        if isinstance(record.args, tuple):
            record.args = tuple(self.redact(a) if isinstance(a, str) else a for a in record.args)
        return True


def install_redaction(secrets: Iterable[str]) -> RedactSecrets:
    redactor = RedactSecrets(secrets)
    for name in REDACTED_LOGGERS:
        target = logging.getLogger(name)
        for existing in [f for f in target.filters if isinstance(f, RedactSecrets)]:
            target.removeFilter(existing)
        target.addFilter(redactor)
    return redactor
