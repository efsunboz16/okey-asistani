"""Etiket şeması (proje planı Faz 8).

Tespit sınıfları: ``tas``, ``el``. Taş kırpıntısının üç sınıflandırma başlığı vardır:
- ``sayi``: 1–13 ve ``sahte`` (14 sınıf),
- ``renk``: kırmızı, mavi, sarı, siyah,
- ``yon``: ``dik`` (rakam okunur) ya da ``ters`` (180° dönük).

Bilinmeyen alan ``None`` tutulur ve eğitimde o başlığın kaybından çıkarılır (indeks -1). Sahte
okeyin rengi oyunda anlam taşımaz, bu yüzden renk başlığı onda da maskelenir.
"""

from __future__ import annotations

import re
import unicodedata
from dataclasses import dataclass

DETECT_CLASSES = ("tas", "el")
NUMBER_CLASSES = (*(str(n) for n in range(1, 14)), "sahte")
COLORS = ("kirmizi", "mavi", "sari", "siyah")
ORIENTATIONS = ("dik", "ters")
HEADS = {"sayi": NUMBER_CLASSES, "renk": COLORS, "yon": ORIENTATIONS}


@dataclass(frozen=True)
class TileLabel:
    sayi: str | None
    renk: str | None = None
    yon: str | None = None

    def __post_init__(self) -> None:
        for head, classes in HEADS.items():
            value = getattr(self, head)
            if value is not None and value not in classes:
                raise ValueError(f"{head}={value!r} şemada yok")

    @property
    def sahte(self) -> bool:
        return self.sayi == "sahte"

    def index(self, head: str) -> int:
        """Başlık sınıf indeksi; bilinmiyor ya da maskeliyse -1."""
        value = getattr(self, head)
        if value is None or (head == "renk" and self.sahte):
            return -1
        return HEADS[head].index(value)

    @property
    def key(self) -> str:
        """okey-tasi-svg dosya adlarıyla aynı anahtar: ``kirmizi-03``, ``sahte-okey``."""
        if self.sahte:
            return "sahte-okey"
        return f"{self.renk}-{int(self.sayi):02d}"

    def to_dict(self) -> dict:
        return {"sayi": self.sayi, "renk": self.renk, "yon": self.yon}

    @classmethod
    def from_dict(cls, d: dict) -> TileLabel:
        return cls(d.get("sayi"), d.get("renk"), d.get("yon"))


_COLOR_WORDS = {
    "kirmizi": "kirmizi",
    "red": "kirmizi",
    "mavi": "mavi",
    "blue": "mavi",
    "sari": "sari",
    "yellow": "sari",
    "orange": "sari",  # Rummikub turuncusu Okey sarısına karşılık gelir
    "siyah": "siyah",
    "black": "siyah",
}
_FAKE_WORDS = {"sahte", "fake", "false"}
_HAND_WORDS = {"el", "hand", "hands"}
_TILE_WORDS = {"tas", "tile", "tiles", "stone"}


def _ascii(text: str) -> str:
    text = text.lower().replace("ı", "i")
    return unicodedata.normalize("NFKD", text).encode("ascii", "ignore").decode()


def parse_class_name(name: str) -> TileLabel | str | None:
    """Dış veri setindeki sınıf adını şemaya çevirir.

    Dönüş: ``TileLabel``; ``"el"`` / ``"tas"`` (yalnız tespit); ``"joker"`` (Rummikub jokeri,
    sahte okey değildir, kaynağa göre karar verilir); anlaşılamazsa ``None``. Tek harfli kısaltmalar
    (``r5``, ``b12``) belirsizdir ve veri setine özel eşleme ister.
    """
    tokens = [t for t in re.split(r"[^a-z0-9]+", _ascii(name)) if t]
    words = set(tokens)
    if words & _HAND_WORDS and len(words) == 1:
        return "el"
    if "joker" in words:
        return "joker"
    if words & _FAKE_WORDS:
        return TileLabel("sahte")
    colors = {_COLOR_WORDS[t] for t in tokens if t in _COLOR_WORDS}
    numbers = [int(t) for t in tokens if t.isdigit()]
    others = words - set(_COLOR_WORDS) - {t for t in tokens if t.isdigit()} - {"okey"}
    if not colors and not numbers and words <= _TILE_WORDS:
        return "tas"
    if others or len(colors) > 1 or len(numbers) != 1 or not 1 <= numbers[0] <= 13:
        return None
    return TileLabel(str(numbers[0]), colors.pop() if colors else None)
