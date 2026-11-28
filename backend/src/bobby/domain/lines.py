def nudge(elder: str) -> str:
    return f"{elder}? {elder} ada tak? Bobby rindu. Tap Bobby sekejap ya."


def worried(elder: str) -> str:
    return f"{elder}, Bobby risau ni. Bobby dah bagitau family."


def relief(elder: str) -> str:
    return f"Yay, {elder} ada! Lega Bobby."


def greeting(elder: str) -> str:
    return f"Hai {elder}!"


def im_okay(elder: str, family: str) -> str:
    return f"Okay! Bobby bagitau {family}, {elder} sihat."


def call_requested(family: str) -> str:
    return f"Okay, Bobby panggil {family} sekarang. Tunggu sekejap ya."


def message_intro(sender: str, text: str) -> str:
    return f"Ada surat dari {sender}! {sender} kata: {text}"


def birthday(name: str) -> str:
    return f"Selamat hari jadi, {name}! Wah, semua lilin padam. Bobby ambil gambar untuk family."


def routine_done(label: str, family: str) -> str:
    return f"Bagus! Bobby bagitau {family}, {label} dah siap."


GREETING = "Hai! Bobby dah bangun. Hari ni macam mana, sihat?"
FAILURE = "Alamak, Bobby pening sekejap. Cuba cakap sekali lagi?"

PHOTO_COMMENTS = (
    "Wah, cantiknya! Bobby hantar kat family.",
    "Sedapnya nampak! Bobby kongsi dengan family ya.",
    "Wah, best ni! Family mesti suka tengok.",
)
