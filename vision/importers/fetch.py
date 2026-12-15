"""Dataverse veri setlerini dosya dosya indirir (yeniden başlatılabilir).

    python -m vision.importers.fetch kuleuven

İnen dosyalar vision/data/raw/<kaynak>/ altına yazılır (git dışı). Boyutu tutan dosya atlanır;
yarım kalan dosya .part olarak yazılır ve baştan indirilir. İsteklerde genel bir istemci adı
kullanılır, kişisel bilgi gönderilmez.
"""

from __future__ import annotations

import argparse
import json
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

USER_AGENT = "okey-asistani-datafetch/0.1"
MAX_DELAY = 600.0  # 429 sonrası en uzun bekleme (sn)
PAUSE = 1.0  # dosyalar arası nezaket beklemesi (sn)
ROOT = Path(__file__).resolve().parents[1] / "data" / "raw"

DATAVERSE = {
    # KU Leuven RDR, "Rummikub Images Annotated Dataset", CC BY 4.0 (vision/SOURCES.md).
    "kuleuven": ("https://rdr.kuleuven.be", "doi:10.48804/AXW1W4"),
}


def _get(url: str, timeout: float = 120.0):
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    return urllib.request.urlopen(req, timeout=timeout)


def retry_delay(attempt: int, retry_after: str | None) -> float:
    """429/5xx sonrası bekleme: sayısal Retry-After'a uy, yoksa 30·2^deneme (üst sınırlı)."""
    if retry_after is not None:
        try:
            return min(float(retry_after), MAX_DELAY)
        except ValueError:
            pass
    return min(30.0 * 2**attempt, MAX_DELAY)


def files_from_version(version: dict) -> list[dict]:
    """Dataverse sürüm kaydından dosyalar: her biri {id, filename, filesize, directory}."""
    return [
        {
            "id": f["dataFile"]["id"],
            "filename": f["dataFile"]["filename"],
            "filesize": f["dataFile"]["filesize"],
            "directory": f.get("directoryLabel") or "",
        }
        for f in version["files"]
    ]


def listing(out: Path, base: str, doi: str) -> tuple[dict, list[dict]]:
    """(sürüm, dosyalar). out/dataset.json varsa ağa çıkmadan oradan okunur."""
    cache = out / "dataset.json"
    if cache.exists():
        version = json.loads(cache.read_text(encoding="utf-8"))["data"]["latestVersion"]
    else:
        with _get(f"{base}/api/datasets/:persistentId/?persistentId={doi}") as r:
            version = json.load(r)["data"]["latestVersion"]
        cache.write_text(json.dumps({"data": {"latestVersion": version}}), encoding="utf-8")
    return version, files_from_version(version)


def _fetch_one(url: str, part: Path, size: int, name: str, retries: int) -> None:
    for attempt in range(retries):
        try:
            with _get(url) as r, open(part, "wb") as fh:
                while chunk := r.read(1 << 20):
                    fh.write(chunk)
            if part.stat().st_size != size:
                raise OSError(f"boyut tutmuyor: {part.stat().st_size} != {size}")
            return
        except urllib.error.HTTPError as e:
            if e.code != 429 and e.code < 500:
                raise
            wait = retry_delay(attempt, e.headers.get("Retry-After"))
            print(
                f"  {name}: HTTP {e.code}, {wait:.0f} sn bekleniyor ({attempt + 1}/{retries})",
                flush=True,
            )
        except OSError as e:
            wait = retry_delay(attempt, None) / 10
            print(f"  {name}: deneme {attempt + 1} başarısız ({e}), {wait:.0f} sn", flush=True)
        time.sleep(wait)
    raise SystemExit(f"{name} indirilemedi")


def download(name: str, retries: int = 8) -> Path:
    base, doi = DATAVERSE[name]
    out = ROOT / name
    out.mkdir(parents=True, exist_ok=True)
    _, files = listing(out, base, doi)
    total = sum(f["filesize"] for f in files)
    done = 0
    for i, f in enumerate(files, 1):
        dest = out / f["directory"] / f["filename"]
        dest.parent.mkdir(parents=True, exist_ok=True)
        if dest.exists() and dest.stat().st_size == f["filesize"]:
            done += f["filesize"]
            continue
        part = dest.with_suffix(dest.suffix + ".part")
        _fetch_one(
            f"{base}/api/access/datafile/{f['id']}", part, f["filesize"], f["filename"], retries
        )
        part.replace(dest)
        done += f["filesize"]
        print(f"[{i}/{len(files)}] {done / total:6.1%} {f['filename']}", flush=True)
        time.sleep(PAUSE)
    print(f"tamam: {len(files)} dosya, {total / 1e9:.2f} GB -> {out}", flush=True)
    return out


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    p.add_argument("source", choices=sorted(DATAVERSE))
    args = p.parse_args(argv)
    sys.stdout.reconfigure(encoding="utf-8")
    download(args.source)


if __name__ == "__main__":
    main()
