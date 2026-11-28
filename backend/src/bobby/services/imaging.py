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
MAX_PIXELS = 4096 * 4096
MAX_OUTPUT_BYTES = 2 * 1024 * 1024


def upright(jpeg: bytes, rotate_ccw: int) -> bytes:
    turn = TURNS.get(rotate_ccw)
    if turn is None:
        return jpeg
    try:
        with Image.open(BytesIO(jpeg)) as image:
            width, height = image.size
            if width * height > MAX_PIXELS:
                logger.warning("photo kept as sent; %dx%d is too large to rotate", width, height)
                return jpeg
            rotated = image.transpose(turn)
            buffer = BytesIO()
            rotated.save(buffer, format="JPEG", quality=JPEG_QUALITY)
    except (UnidentifiedImageError, Image.DecompressionBombError, OSError) as exc:
        logger.warning("photo kept as sent; could not rotate: %s", exc)
        return jpeg
    output = buffer.getvalue()
    if len(output) > MAX_OUTPUT_BYTES:
        logger.warning("photo kept as sent; rotated copy is %d bytes", len(output))
        return jpeg
    return output
