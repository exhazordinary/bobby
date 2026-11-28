import logging
from io import BytesIO

from PIL import Image, UnidentifiedImageError

logger = logging.getLogger(__name__)

TURNS = {
    90: Image.Transpose.ROTATE_90,
    180: Image.Transpose.ROTATE_180,
    270: Image.Transpose.ROTATE_270,
}
JPEG_QUALITY = 88


def upright(jpeg: bytes, rotate_ccw: int) -> bytes:
    turn = TURNS.get(rotate_ccw)
    if turn is None:
        return jpeg
    try:
        with Image.open(BytesIO(jpeg)) as image:
            rotated = image.transpose(turn)
            buffer = BytesIO()
            rotated.save(buffer, format="JPEG", quality=JPEG_QUALITY)
    except (UnidentifiedImageError, OSError) as exc:
        logger.warning("photo kept as sent; could not rotate: %s", exc)
        return jpeg
    return buffer.getvalue()
