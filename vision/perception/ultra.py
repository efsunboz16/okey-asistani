"""Ultralytics'i projeye özel, dışarıya veri göndermeyen ayarlarla yükler (ADR 0010).

Ultralytics varsayılan olarak kullanım istatistiği gönderir (``sync``) ve eksik paketleri pip ile
kendisi kurar. ``setup`` Ultralytics içe aktarılmadan önce çağrılır:
- ayar dosyasını ``vision/data/ultralytics`` altına taşır (kullanıcının genel ayarına dokunmaz),
- ``sync`` ayarını kapatır,
- kendiliğinden kurulumu kapatır.
"""

from __future__ import annotations

import os
import sys
from pathlib import Path

from vision.dataset import DATA

CONFIG_DIR = DATA / "ultralytics"


def setup(config_dir: Path = CONFIG_DIR):
    if "ultralytics" in sys.modules and os.environ.get("YOLO_CONFIG_DIR") != str(config_dir):
        raise RuntimeError("ultralytics ultra.setup() çağrılmadan önce içe aktarılmış")
    config_dir.mkdir(parents=True, exist_ok=True)
    os.environ["YOLO_CONFIG_DIR"] = str(config_dir)
    os.environ["YOLO_AUTOINSTALL"] = "false"
    os.environ.setdefault("YOLO_VERBOSE", "true")
    from ultralytics import YOLO
    from ultralytics.utils import SETTINGS

    wanted = {
        "sync": False,
        "datasets_dir": str(DATA),
        "weights_dir": str(DATA / "models" / "weights"),
        "runs_dir": str(DATA / "runs"),
    }
    if any(SETTINGS.get(k) != v for k, v in wanted.items()):
        SETTINGS.update(wanted)
    return YOLO
