import json
import os
import subprocess
import sys

import pytest

from vision import dataset
from vision.dataset import Box, Record

pytest.importorskip("ultralytics")

from vision.perception import detector  # noqa: E402


def test_ultra_setup_uses_private_settings_with_sync_off(tmp_path):
    code = (
        "from pathlib import Path; from vision.perception import ultra;"
        f"ultra.setup(Path(r'{tmp_path}'));"
        "from ultralytics.utils import SETTINGS, AUTOINSTALL;"
        "print(SETTINGS['sync'], AUTOINSTALL, SETTINGS.file)"
    )
    env = dict(os.environ)
    env.pop("YOLO_CONFIG_DIR", None)
    out = (
        subprocess.run(
            [sys.executable, "-c", code],
            capture_output=True,
            text=True,
            env=env,
            check=True,
            timeout=300,
        )
        .stdout.strip()
        .splitlines()[-1]
        .split()
    )
    assert out[0] == "False" and out[1] == "False"
    assert str(tmp_path) in out[2]


def test_data_yaml_points_to_splits(tmp_path):
    text = detector.data_yaml(tmp_path)
    assert f"path: {tmp_path.as_posix()}" in text
    assert "train: train/images" in text and "test: test/images" in text
    assert "0: tas" in text and "1: el" in text


def test_subset_lists_group_test_images(tmp_path):
    holdout = dataset.Holdout(sets={"H"}, lightings={"los"})
    recs = [
        Record("raw/a/x.jpg", 10, 10, "s", "H", "gun_isigi", True, [Box("tas", (0, 0, 5, 5))]),
        Record("synth/y.jpg", 10, 10, "s", "A", "los", False, []),
        Record("synth/z.jpg", 10, 10, "s", "A", "gun_isigi", False, []),
    ]
    for split in ("test", "train", "val"):
        (tmp_path / split / "images").mkdir(parents=True)
    lists = detector.subset_lists(recs, holdout, tmp_path)
    assert set(lists) == {"set-H", "isik-los"}
    lines = lists["set-H"].read_text(encoding="utf-8").split()
    assert lines == [(tmp_path / "test" / "images" / "raw_a_x.jpg").as_posix()]
    assert json.loads((tmp_path / "subsets.json").read_text())["set-H"] == 1
