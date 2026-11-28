import time as systime
from collections.abc import Callable
from datetime import datetime, time, timedelta


class BobbyClock:
    def __init__(
        self,
        start: datetime,
        speed: float,
        source: Callable[[], float] = systime.monotonic,
    ) -> None:
        if speed <= 0:
            raise ValueError("speed must be positive")
        self._source = source
        self._speed = speed
        self._anchor_real = source()
        self._anchor = start

    def now(self) -> datetime:
        elapsed = self._source() - self._anchor_real
        return self._anchor + timedelta(seconds=elapsed * self._speed)

    def jump(self, delta: timedelta) -> datetime:
        return self._rebase(self.now() + delta)

    def set_time(self, at: time) -> datetime:
        now = self.now()
        target = datetime.combine(now.date(), at)
        if target <= now:
            target += timedelta(days=1)
        return self._rebase(target)

    def _rebase(self, target: datetime) -> datetime:
        self._anchor_real = self._source()
        self._anchor = target
        return target
