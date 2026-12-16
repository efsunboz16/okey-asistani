from __future__ import annotations

import numpy as np

from vision.perception import observe
from vision.synth import gamevideo as gv


class FakeVideo:
    def __init__(self, images):
        self.images = images

    def frames(self):
        for i, img in enumerate(self.images):
            yield gv.Frame(i * gv.FRAME_MS, img, False, [None] * 4)


def test_observe_runs_backend_only_when_frame_changes():
    calls = []

    def backend(img):
        calls.append(img)
        return [], [{"b": [1.0, 2.0, 3.0, 4.0], "s": 4, "r": 1, "c": 0.99}]

    still = np.full((gv.H, gv.W, 3), 90, np.uint8)
    moved = still.copy()
    moved[100:160, 100:140] = 240
    recs = list(observe.observe_video(FakeVideo([still, still, moved, moved]), backend))
    assert len(calls) == 2
    assert [r["run"] for r in recs] == [True, False, True, False]
    assert [r["t"] for r in recs] == [0, 150, 300, 450]
    assert recs[1]["tiles"] == recs[0]["tiles"]
    assert recs[0]["w"] == gv.W and recs[0]["h"] == gv.H
    assert recs[0]["el"] is False and recs[0]["hands"] == []


def test_observe_without_skip_runs_every_frame():
    n = []

    def backend(img):
        n.append(1)
        return [[5.0, 6.0, 7.0, 8.0]], []

    still = np.zeros((gv.H, gv.W, 3), np.uint8)
    recs = list(observe.observe_video(FakeVideo([still] * 3), backend, skip=False))
    assert len(n) == 3 and all(r["el"] for r in recs)
    assert recs[0]["hands"] == [[5.0, 6.0, 7.0, 8.0]]


def test_heads_to_observation_fields():
    sayi = np.zeros(14)
    sayi[4] = 3.0
    renk = np.zeros(4)
    renk[2] = 1.0
    s, r, c = observe.heads((sayi, renk), (1.0, 1.0))
    assert (s, r) == (4, 2)
    expected = np.exp(3.0) / (np.exp(3.0) + 13)
    assert abs(c - expected) < 1e-6
