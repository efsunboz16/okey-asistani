"""Label Studio köprüsü: elle düzeltme ve aktif öğrenme döngüsü.

Label Studio projeden ayrı bir araçtır (``uv tool install label-studio``). Bu modül yalnız dosya
biçimlerini çevirir:

    python -m vision.labelstudio config > ls-config.xml         # proje etiket arayüzü
    python -m vision.labelstudio export rf-okey [--scores s.json]  # manifest -> ön etiketli görev
    python -m vision.labelstudio import rf-okey export.json     # düzeltilen -> manifest

Görevler mevcut kutuları "tahmin" olarak taşır, insan yalnız yanlışları düzeltir. ``--scores``
(görüntü -> model güveni, Faz 9 modelinden) verilirse görevler en düşük güvenden başlayarak
sıralanır; puansız görüntüler en başa gelir.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from vision import dataset
from vision.dataset import DATA, Box, Record
from vision.schema import DETECT_CLASSES, HEADS, TileLabel

URL_PREFIX = "/data/local-files/?d="  # LABEL_STUDIO_LOCAL_FILES_DOCUMENT_ROOT = vision/data


def label_config() -> str:
    lines = [
        "<View>",
        '  <Image name="image" value="$image" zoom="true"/>',
        '  <RectangleLabels name="kutu" toName="image">',
        *[f'    <Label value="{c}"/>' for c in DETECT_CLASSES],
        "  </RectangleLabels>",
    ]
    for head, classes in HEADS.items():
        lines.append(
            f'  <Choices name="{head}" toName="image" perRegion="true" choice="single" '
            f'showInline="true" visibleWhen="region-selected">'
        )
        lines += [f'    <Choice value="{c}"/>' for c in classes]
        lines.append("  </Choices>")
    lines.append("</View>")
    return "\n".join(lines) + "\n"


def to_task(rec: Record, url_prefix: str = URL_PREFIX, score: float | None = None) -> dict:
    result = []
    for k, b in enumerate(rec.boxes):
        x, y, w, h = b.bbox
        geom = {
            "x": round(100 * x / rec.width, 4),
            "y": round(100 * y / rec.height, 4),
            "width": round(100 * w / rec.width, 4),
            "height": round(100 * h / rec.height, 4),
            "rotation": 0,
        }
        common = {
            "id": f"r{k}",
            "to_name": "image",
            "original_width": rec.width,
            "original_height": rec.height,
            "image_rotation": 0,
        }
        result.append(
            common
            | {
                "type": "rectanglelabels",
                "from_name": "kutu",
                "value": geom | {"rectanglelabels": [b.cls]},
            }
        )
        if b.label is None:
            continue
        for head in HEADS:
            value = getattr(b.label, head)
            if value is not None:
                result.append(
                    common
                    | {"type": "choices", "from_name": head, "value": geom | {"choices": [value]}}
                )
    prediction = {"model_version": "manifest", "result": result}
    if score is not None:
        prediction["score"] = score
    return {
        "data": {"image": url_prefix + rec.image, "record": rec.image},
        "predictions": [prediction],
    }


def to_tasks(
    records: list[Record], url_prefix: str = URL_PREFIX, scores: dict[str, float] | None = None
) -> list[dict]:
    scores = scores or {}
    order = sorted(records, key=lambda r: (r.image in scores, scores.get(r.image, 0.0)))
    return [to_task(r, url_prefix, scores.get(r.image)) for r in order]


def _record_from_result(base: Record, result: list[dict]) -> Record:
    regions: dict[str, dict] = {}
    for r in result:
        reg = regions.setdefault(r["id"], {})
        if r["type"] == "rectanglelabels":
            v = r["value"]
            w, h = r.get("original_width", base.width), r.get("original_height", base.height)
            reg["cls"] = v["rectanglelabels"][0]
            reg["bbox"] = (
                round(v["x"] * w / 100, 2),
                round(v["y"] * h / 100, 2),
                round(v["width"] * w / 100, 2),
                round(v["height"] * h / 100, 2),
            )
        elif r["type"] == "choices" and r["from_name"] in HEADS:
            reg[r["from_name"]] = r["value"]["choices"][0]
    boxes = []
    for reg in regions.values():
        if "cls" not in reg:
            continue
        label = None
        if reg["cls"] == "tas" and any(h in reg for h in HEADS):
            label = TileLabel(reg.get("sayi"), reg.get("renk"), reg.get("yon"))
        boxes.append(Box(reg["cls"], reg["bbox"], label))
    return Record(
        base.image, base.width, base.height, base.source, base.set, base.lighting, base.real, boxes
    )


def from_export(export: list[dict], records: list[Record]) -> list[Record]:
    """Label Studio JSON dışa aktarımından düzeltilmiş kayıtlar (yalnız iptal edilmemiş, son ek)."""
    by_image = {r.image: r for r in records}
    out = []
    for task in export:
        anns = [a for a in task.get("annotations", []) if not a.get("was_cancelled")]
        base = by_image.get(task["data"].get("record"))
        if not anns or base is None:
            continue
        out.append(_record_from_result(base, anns[-1]["result"]))
    return out


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("config")
    e = sub.add_parser("export")
    e.add_argument("manifest")
    e.add_argument("--scores", type=Path)
    e.add_argument("--limit", type=int)
    i = sub.add_parser("import")
    i.add_argument("manifest")
    i.add_argument("export", type=Path)
    args = p.parse_args(argv)
    sys.stdout.reconfigure(encoding="utf-8")
    if args.cmd == "config":
        print(label_config(), end="")
        return
    path = DATA / "manifests" / f"{args.manifest}.jsonl"
    records = dataset.read_jsonl(path)
    if args.cmd == "export":
        scores = json.loads(args.scores.read_text(encoding="utf-8")) if args.scores else None
        tasks = to_tasks(records, scores=scores)[: args.limit]
        out = DATA / "labelstudio" / f"{args.manifest}-tasks.json"
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(json.dumps(tasks), encoding="utf-8")
        print(f"{len(tasks)} görev -> {out}")
    else:
        fixed = {
            r.image: r
            for r in from_export(json.loads(args.export.read_text(encoding="utf-8")), records)
        }
        merged = [fixed.get(r.image, r) for r in records]
        dataset.write_jsonl(path, merged)
        print(f"{len(fixed)} kayıt düzeltildi -> {path}")


if __name__ == "__main__":
    main()
