"""KU Leuven "Rummikub Images Annotated Dataset" (CC BY 4.0) içe aktarıcısı.

    python -m vision.importers.fetch kuleuven      # önce indir
    python -m vision.importers.kuleuven            # -> data/manifests/kuleuven.jsonl

Etiketler VGG Image Annotator (VIA) biçimindedir:
- her bölge bir dikdörtgendir,
- ``number`` alanı 1–13 ya da ``J`` (joker) değerini alır,
- ``color`` alanı Orange, Blue, Red ya da Black değerini alır.

Koordinatlar EXIF yönü uygulanmış görüntüye göredir; kayıt boyutu da öyle tutulur. Turuncu Okey
sarısına eşlenir. Joker sahte okey değildir, etiketsiz ``tas`` olarak yalnız tespitte kullanılır.

Fotoğraflarda iki ayrı taş takımı vardır:
- ``20220716_*``: beyaz taşlar, gri masa → set ``kuleuven-a``,
- ``BL3_*``: krem taşlar, ahşap masa → set ``kuleuven-b``.

Işık koşulu kayıtlı değildir (``bilinmiyor``).
"""

from __future__ import annotations

import json
from pathlib import Path

from PIL import Image

from vision import dataset
from vision.dataset import DATA, Box, Record
from vision.schema import TileLabel

COLORS = {"Orange": "sari", "Blue": "mavi", "Red": "kirmizi", "Black": "siyah"}
SOURCE = "kuleuven"


def _set_name(filename: str) -> str:
    return "kuleuven-b" if filename.upper().startswith("BL3_") else "kuleuven-a"


def _oriented_size(path: Path) -> tuple[int, int]:
    with Image.open(path) as im:
        w, h = im.size
        orientation = im.getexif().get(274, 1)
    return (h, w) if orientation in (5, 6, 7, 8) else (w, h)


def _box(region: dict) -> Box | None:
    s, a = region["shape_attributes"], region.get("region_attributes", {})
    if s.get("name") != "rect":
        return None
    bbox = (float(s["x"]), float(s["y"]), float(s["width"]), float(s["height"]))
    number = str(a.get("number", "")).strip()
    if number.isdigit() and 1 <= int(number) <= 13 and a.get("color") in COLORS:
        return Box("tas", bbox, TileLabel(number, COLORS[a["color"]]))
    return Box("tas", bbox, None)  # joker ya da eksik etiket


def import_dataset(
    src: Path = DATA / "raw" / SOURCE, root: Path = DATA
) -> tuple[list[Record], list[str]]:
    via = json.loads((src / "rummikub.json").read_text(encoding="utf-8"))
    entries: dict[str, list[dict]] = {}
    for entry in via.values():
        entries.setdefault(entry["filename"], []).append(entry)
    recs, missing = [], []
    for filename, cands in sorted(entries.items()):
        path = src / "images" / filename
        if not path.is_file():
            missing.append(filename)
            continue
        size = path.stat().st_size
        entry = next((e for e in cands if e.get("size") == size), cands[0])  # yinelenen kayıt
        w, h = _oriented_size(path)
        boxes = [b for b in map(_box, entry.get("regions", [])) if b is not None]
        recs.append(
            Record(
                path.relative_to(root).as_posix(),
                w,
                h,
                SOURCE,
                _set_name(filename),
                "bilinmiyor",
                True,
                boxes,
            )
        )
    return recs, missing


def main() -> None:
    recs, missing = import_dataset()
    n = dataset.write_jsonl(DATA / "manifests" / f"{SOURCE}.jsonl", recs)
    print(f"{n} görüntü, {sum(len(r.boxes) for r in recs)} kutu; eksik görüntü: {len(missing)}")


if __name__ == "__main__":
    main()
