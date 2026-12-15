"""YOLO biçimindeki dış veri setlerini (Roboflow "YOLOv8/YOLO11" dışa aktarımı) içe aktarır.

    python -m vision.importers.yolo vision/data/raw/roboflow/<ad> --source rf-<ad> \\
        [--set <taş seti adı>] [--map eslem.json] [--joker sahte|tas]

Sınıf adları ``schema.parse_class_name`` ile çevrilir. Çevrilemeyen adlar için ``--map`` JSON'u
verilir: ``{"r5": "kirmizi-05", "fake": "sahte", "hand": "el", "board": "skip"}``. Rummikub
setlerinde joker sahte okey değildir: varsayılan ``--joker tas`` onu etiketsiz taş olarak tutar
(yalnız tespitte kullanılır). Okey setlerinde joker sahte okeyi gösteriyorsa ``--joker sahte``.
Segmentasyon çokgenleri sınırlayıcı kutuya indirgenir. Çıktı: ``data/manifests/<source>.jsonl``.
"""

from __future__ import annotations

import argparse
import json
import re
from pathlib import Path

from PIL import Image

from vision import dataset
from vision.dataset import DATA, Record
from vision.schema import TileLabel, parse_class_name

IMAGE_EXT = {".jpg", ".jpeg", ".png", ".bmp", ".webp"}


def _unquote(s: str) -> str:
    s = s.strip()
    return s[1:-1] if len(s) >= 2 and s[0] == s[-1] and s[0] in "'\"" else s


def read_names(text: str) -> list[str]:
    """``data.yaml`` içindeki ``names`` alanı: satır içi liste, blok liste ya da sözlük."""
    lines = text.splitlines()
    for i, line in enumerate(lines):
        m = re.match(r"^names\s*:\s*(.*)$", line)
        if not m:
            continue
        inline = m.group(1).strip()
        if inline.startswith("["):
            body = inline.strip("[]")
            return [_unquote(x) for x in re.findall(r"'[^']*'|\"[^\"]*\"|[^,]+", body) if x.strip()]
        names: dict[int, str] = {}
        for j, item in enumerate(lines[i + 1 :]):
            if not item.startswith((" ", "\t")) or not item.strip():
                break
            item = item.strip()
            if item.startswith("-"):
                names[j] = _unquote(item[1:])
            else:
                k, _, v = item.partition(":")
                names[int(k)] = _unquote(v)
        return [names[k] for k in sorted(names)]
    raise SystemExit("data.yaml içinde names bulunamadı")


def _from_override(value: str) -> tuple[str, TileLabel | None] | None:
    if value == "skip":
        return None
    if value in ("el", "tas"):
        return (value, None)
    if value in ("sahte", "sahte-okey"):
        return ("tas", TileLabel("sahte"))
    renk, sayi = value.split("-")
    return ("tas", TileLabel(str(int(sayi)), renk))


def class_map(
    names: list[str], overrides: dict[str, str], joker: str = "tas"
) -> dict[str, tuple[str, TileLabel | None] | None]:
    out, unknown = {}, []
    for name in names:
        if name in overrides:
            out[name] = _from_override(overrides[name])
            continue
        parsed = parse_class_name(name)
        if isinstance(parsed, TileLabel):
            out[name] = ("tas", parsed)
        elif parsed == "joker":
            out[name] = ("tas", TileLabel("sahte")) if joker == "sahte" else ("tas", None)
        elif parsed in ("el", "tas"):
            out[name] = (parsed, None)
        else:
            unknown.append(name)
    if unknown:
        raise SystemExit(f"eşlenemeyen sınıflar (--map ile verin): {unknown}")
    return out


def _label_file(img: Path) -> Path:
    parts = list(img.parts)
    idx = len(parts) - 1 - parts[::-1].index("images")
    parts[idx] = "labels"
    return Path(*parts).with_suffix(".txt")


def import_folder(
    folder: Path,
    root: Path = DATA,
    source: str = "roboflow",
    set_name: str | None = None,
    overrides: dict[str, str] | None = None,
    joker: str = "tas",
    lighting: str = "bilinmiyor",
) -> list[Record]:
    names = read_names((folder / "data.yaml").read_text(encoding="utf-8"))
    cmap = class_map(names, overrides or {}, joker)
    recs = []
    for img in sorted(p for p in folder.rglob("*") if p.suffix.lower() in IMAGE_EXT):
        if "images" not in img.parts:
            continue
        lab = _label_file(img)
        lines = lab.read_text(encoding="utf-8").splitlines() if lab.exists() else []
        with Image.open(img) as im:
            w, h = im.size
        boxes = []
        for b in dataset.parse_yolo(lines, w, h, names):
            mapped = cmap[b.cls]
            if mapped is None:
                continue
            x, y, bw, bh = (round(v, 2) for v in b.bbox)
            boxes.append(dataset.Box(mapped[0], (x, y, bw, bh), mapped[1]))
        rel = img.relative_to(root).as_posix()
        recs.append(Record(rel, w, h, source, set_name or source, lighting, True, boxes))
    return recs


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    p.add_argument("folder", type=Path)
    p.add_argument("--source", required=True)
    p.add_argument("--set", dest="set_name")
    p.add_argument("--map", type=Path, help="sınıf adı eşleme JSON'u")
    p.add_argument("--joker", choices=["tas", "sahte"], default="tas")
    p.add_argument("--lighting", default="bilinmiyor")
    args = p.parse_args(argv)
    overrides = json.loads(args.map.read_text(encoding="utf-8")) if args.map else {}
    recs = import_folder(
        args.folder.resolve(),
        DATA,
        args.source,
        args.set_name,
        overrides,
        args.joker,
        args.lighting,
    )
    n = dataset.write_jsonl(DATA / "manifests" / f"{args.source}.jsonl", recs)
    print(f"{n} görüntü, {sum(len(r.boxes) for r in recs)} kutu -> manifests/{args.source}.jsonl")


if __name__ == "__main__":
    main()
