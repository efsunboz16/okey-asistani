"""okey-tasi-svg yüzlerini (MIT, vision/SOURCES.md) Edge headless ile PNG'ye çevirir.

    python -m vision.synth.svgfaces            # vision/data/faces/svg-okeytasi/<anahtar>.png

Tüm taşlar tek bir HTML sayfasına ızgara olarak dizilir, Edge saydam arka planla tek ekran
görüntüsü alır, görüntü hücrelere bölünür. Böylece 53 taş için tek tarayıcı açılışı yeter.
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

from vision.dataset import DATA
from vision.schema import COLORS

W, H = 80, 110  # SVG viewBox
SVG_DIR = DATA / "raw" / "okey-tasi-svg" / "svg"
SET_NAME = "svg-okeytasi"


def tile_keys() -> list[str]:
    return [f"{c}-{n:02d}" for c in COLORS for n in range(1, 14)] + ["sahte-okey"]


def find_edge() -> str | None:
    for cand in (
        shutil.which("msedge"),
        os.path.expandvars(r"%ProgramFiles(x86)%\Microsoft\Edge\Application\msedge.exe"),
        os.path.expandvars(r"%ProgramFiles%\Microsoft\Edge\Application\msedge.exe"),
    ):
        if cand and Path(cand).is_file():
            return cand
    return None


def sheet_html(svgs: list[str], scale: int, cols: int) -> str:
    cells = []
    for i, svg in enumerate(svgs):
        r, c = divmod(i, cols)
        svg = re.sub(r'width="[\d.]+" height="[\d.]+"', "", svg, count=1)
        svg = svg.replace("<svg ", f'<svg width="{W * scale}" height="{H * scale}" ', 1)
        cells.append(f'<div style="left:{c * W * scale}px;top:{r * H * scale}px">{svg}</div>')
    return (
        "<!DOCTYPE html><html><head><style>"
        "html,body{margin:0;background:transparent}div{position:absolute;line-height:0}"
        "</style></head><body>" + "".join(cells) + "</body></html>"
    )


def slice_sheet(sheet: np.ndarray, n: int, scale: float, cols: int) -> list[np.ndarray]:
    w, h = round(W * scale), round(H * scale)
    out = []
    for i in range(n):
        r, c = divmod(i, cols)
        out.append(sheet[r * h : (r + 1) * h, c * w : (c + 1) * w].copy())
    return out


def rasterize(
    svg_dir: Path = SVG_DIR,
    out_dir: Path = DATA / "faces" / SET_NAME,
    keys: list[str] | None = None,
    scale: int = 4,
    cols: int = 8,
) -> Path:
    edge = find_edge()
    if edge is None:
        raise SystemExit("Microsoft Edge bulunamadı")
    keys = keys or tile_keys()
    svgs = [(svg_dir / f"{k}.svg").read_text(encoding="utf-8") for k in keys]
    rows = -(-len(keys) // cols)
    width, height = min(cols, len(keys)) * W * scale, rows * H * scale
    with tempfile.TemporaryDirectory() as tmp:
        page, shot = Path(tmp) / "sheet.html", Path(tmp) / "sheet.png"
        page.write_text(sheet_html(svgs, scale, cols), encoding="utf-8")
        subprocess.run(
            [
                edge,
                "--headless=new",
                "--disable-gpu",
                "--hide-scrollbars",
                "--force-device-scale-factor=1",
                "--default-background-color=00000000",
                f"--user-data-dir={Path(tmp) / 'profile'}",
                f"--window-size={width},{height}",
                f"--screenshot={shot}",
                page.as_uri(),
            ],
            check=True,
            capture_output=True,
            timeout=120,
        )
        sheet = np.asarray(Image.open(shot).convert("RGBA"))
    out_dir.mkdir(parents=True, exist_ok=True)
    for key, cell in zip(keys, slice_sheet(sheet, len(keys), scale, cols), strict=True):
        Image.fromarray(cell).save(out_dir / f"{key}.png")
    return out_dir


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    p.add_argument("--scale", type=int, default=4)
    args = p.parse_args(argv)
    print(rasterize(scale=args.scale))


if __name__ == "__main__":
    main()
