from __future__ import annotations

from collections import namedtuple

import cv2
import numpy as np
import pytest

from vision.synth import gamevideo as gv

Ev = namedtuple("Ev", "type seat tile")
DRAW, TAKE, DISCARD, WIN = 1, 2, 3, 5


def test_face_key_follows_engine_tile_code():
    assert gv.face_key(0) == "sari-01"
    assert gv.face_key(1 * 13 + 4) == "mavi-05"
    assert gv.face_key(2 * 13 + 12) == "siyah-13"
    assert gv.face_key(3 * 13 + 8) == "kirmizi-09"
    assert gv.face_key(52) == "sahte-okey"


def test_truth_events_hide_others_draw_and_stop_at_win():
    log = [
        Ev(0, -1, 29),  # dağıtım
        Ev(DISCARD, 1, 39),
        Ev(TAKE, 2, 39),
        Ev(DISCARD, 2, 52),
        Ev(DRAW, 3, 37),
        Ev(DISCARD, 3, 22),
        Ev(DRAW, 0, 11),
        Ev(DISCARD, 0, 4),
        Ev(DRAW, 1, 8),  # kazanan sağ: çekişi görünmez, atışı yok
        Ev(WIN, 1, 8),
    ]
    assert gv.truth_events(log) == [
        (DISCARD, 1, 39),
        (TAKE, 2, 39),
        (DISCARD, 2, 52),
        (DRAW, 3, -1),
        (DISCARD, 3, 22),
        (DRAW, 0, 11),
        (DISCARD, 0, 4),
    ]


def test_truth_events_keep_visible_last_take():
    log = [Ev(DISCARD, 0, 4), Ev(TAKE, 1, 4), Ev(WIN, 1, 4)]
    assert gv.truth_events(log) == [(DISCARD, 0, 4), (TAKE, 1, 4)]


def _noisy(img: np.ndarray, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    out = img.astype(np.float32) + rng.normal(0, 8, img.shape)
    out = np.clip(out, 0, 255).astype(np.uint8)
    ok, buf = cv2.imencode(".jpg", out, [cv2.IMWRITE_JPEG_QUALITY, 80])
    return cv2.imdecode(buf, cv2.IMREAD_UNCHANGED)


def test_change_detector_ignores_noise_but_sees_one_tile():
    base = np.full((480, 640, 3), 90, np.uint8)
    a = gv.thumb(_noisy(base, 1))
    assert not gv.changed(a, gv.thumb(_noisy(base, 2)))
    moved = base.copy()
    moved[200:256, 300:341] = 235  # 41×56 piksellik tek taş
    assert gv.changed(a, gv.thumb(_noisy(moved, 3)))


@pytest.fixture(scope="module")
def video():
    faces = {k: np.full((220, 160, 4), 255, np.uint8) for k in [gv.face_key(t) for t in range(53)]}
    v = gv.GameVideo(faces, deal_seed=7, starting_seat=1, seed=3, set_name="test")
    return v, list(v.frames(render=False))


def test_video_truth_matches_engine_game(video):
    t = video[0].truth
    assert t["starting_seat"] == 1
    assert len(t["hand"]) == 14
    assert 0 <= t["gosterge"] < 53
    types = {e["type"] for e in t["events"]}
    assert types <= {DRAW, TAKE, DISCARD}
    times = [e["t"] for e in t["events"]]
    assert times == sorted(times)
    assert t["start_t"] < times[0]
    for zone in t["zones"].values():
        q = np.array(zone)
        assert q.shape == (4, 2) and (q >= 0).all() and (q <= 1).all()


def test_video_frames_have_no_hand_when_event_is_done(video):
    v, frames = video
    assert frames[0].t == 0
    assert all(b.t - a.t == gv.FRAME_MS for a, b in zip(frames, frames[1:], strict=False))
    by_t = {f.t: f for f in frames}
    for e in v.truth["events"]:
        assert not by_t[e["t"]].hand
    assert any(f.hand for f in frames)
    assert next(iter(v.frames())).image.shape == (gv.H, gv.W, 3)


def test_pile_tops_lie_in_their_zones(video):
    v, frames = video
    last = frames[-1]
    for seat, center in enumerate(last.pile_centers):
        if center is None:
            continue
        q = (np.array(v.truth["zones"][f"atik_{seat}"]) * [gv.W, gv.H]).astype(np.float32)
        assert cv2.pointPolygonTest(q, (float(center[0]), float(center[1])), False) > 0


def test_video_is_deterministic():
    faces = {k: np.full((220, 160, 4), 200, np.uint8) for k in [gv.face_key(t) for t in range(53)]}
    a = gv.GameVideo(faces, deal_seed=5, starting_seat=0, seed=1, set_name="x")
    b = gv.GameVideo(faces, deal_seed=5, starting_seat=0, seed=1, set_name="x")
    fa, fb = next(iter(a.frames())), next(iter(b.frames()))
    assert np.array_equal(fa.image, fb.image)
    assert a.truth == b.truth


def test_rack_truth_starts_with_initial_rack(video):
    v, _ = video
    rt = v.truth["rack_truth"]
    first = sorted(tile for _, _, tile in rt[0]["slots"])
    assert rt[0]["t"] == 0
    assert first == sorted(t for t, _ in (s for s in v.initial.rack if s is not None))
    assert [r["t"] for r in rt] == sorted(r["t"] for r in rt)
    for r in rt:
        for cx, cy, _ in r["slots"]:
            assert 0 <= cx <= 1 and 0 <= cy <= 1
