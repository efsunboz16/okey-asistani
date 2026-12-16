"""Sentetik oyun videosu: simülatördeki bir oyunu sabit kameradan masa görüntüsüne çevirir.

ADR 0011 madde 6. Görüntüde şunlar var:
- benim ıstakam (iki kat),
- dört atık yığını (her biri sahibinin sağında, üstteki taş görünür),
- deste ve gösterge.

Her hamlede el kadraja girer, taşı taşır ve çıkar; ardından sahne bir süre sabit kalır.
Kareler telefonun işleme hızında üretilir (``FRAME_MS``, Faz 9 ölçümü ~150 ms/kare).

Gerçek olayların zamanı, olaydan sonra elin kadrajdan çıktığı ilk karedir. Gecikme ölçümü bu
zamandan başlar. Koltuklar uygulamadaki gibidir: 0 ben, 1 sağ, 2 karşı, 3 sol.
"""

from __future__ import annotations

import math
import random
from collections.abc import Iterator
from dataclasses import dataclass

import cv2
import numpy as np

from vision.synth import augment, compose

FRAME_MS = 150
W, H = 640, 480
TILE_H = 56.0
TILE_W = TILE_H * 160 / 220
SLOTS = 13  # ıstaka katı başına yuva
ENGINE_COLORS = ("sari", "mavi", "siyah", "kirmizi")  # motorun renk sırası
FAKE = 52

# okey_engine.EventType değerleri
DEAL, DRAW, TAKE, DISCARD, SHOW = 0, 1, 2, 3, 4

# Yerleşim (perspektiften önceki tuval koordinatları)
_PITCH = TILE_W * 1.03
_RACK_X0 = (W - SLOTS * _PITCH) / 2 - 6
_RACK_Y0 = 333.0
_ROW_CY = (_RACK_Y0 + TILE_H * 0.05 + TILE_H / 2, _RACK_Y0 + TILE_H * 0.05 + TILE_H * 1.62)
PILE_CENTERS = ((565.0, 255.0), (565.0, 75.0), (75.0, 75.0), (75.0, 255.0))
DESTE = (290.0, 170.0)
GOSTERGE = (352.0, 176.0)
_HAND_EDGE = ((W / 2, H + 40.0), (W + 40.0, H / 2), (W / 2, -40.0), (-40.0, H / 2))


def face_key(tile: int) -> str:
    """Motor taş kodu (renk*13 + sayı-1, sahte 52) → yüz dosyası adı."""
    if tile == FAKE:
        return "sahte-okey"
    return f"{ENGINE_COLORS[tile // 13]}-{tile % 13 + 1:02d}"


def truth_events(log) -> list[tuple[int, int, int]]:
    """Motor günlüğünden kameranın görebileceği olaylar.

    Başkalarının desteden çektiği taş görünmez (-1). Oyun kazanç ya da deste bitişiyle durur;
    sondaki atışsız bir başkası-çekişi (kazananın son çekişi) görünmediği için atılır.
    """
    out: list[tuple[int, int, int]] = []
    for e in log:
        t = int(getattr(e.type, "value", e.type))
        if t in (DEAL, SHOW):
            continue
        if t not in (DRAW, TAKE, DISCARD):
            break
        tile = -1 if t == DRAW and e.seat != 0 else int(e.tile)
        out.append((t, int(e.seat), tile))
    if out and out[-1][0] == DRAW and out[-1][1] != 0:
        out.pop()
    return out


# --- değişiklik algılama (telefondaki Kotlin ile aynı kural) ---------------------------------

THUMB = (80, 60)
CHANGE_LEVEL = 12  # gri düzey farkı
CHANGE_CELLS = 4  # bu kadar küçük hücre değişirse kare yeniden işlenir


def thumb(img: np.ndarray) -> np.ndarray:
    gray = cv2.cvtColor(img, cv2.COLOR_RGB2GRAY)
    return cv2.resize(gray, THUMB, interpolation=cv2.INTER_AREA).astype(np.int16)


def changed(a: np.ndarray, b: np.ndarray) -> bool:
    return int((np.abs(a - b) > CHANGE_LEVEL).sum()) >= CHANGE_CELLS


# --- oyun videosu ------------------------------------------------------------------------------


@dataclass
class Frame:
    t: int
    image: np.ndarray | None  # RGB
    hand: bool
    pile_centers: list[tuple[float, float] | None]


@dataclass
class _State:
    rack: list[tuple[int, float] | None]  # yuva → (taş, açı)
    piles: list[list[tuple[int, float, float, float]]]  # (taş, dx, dy, açı)


def _slot_center(slot: int) -> tuple[float, float]:
    row, col = divmod(slot, SLOTS)
    return (_RACK_X0 + 6 + _PITCH * (col + 0.5), _ROW_CY[row])


def _back_face() -> np.ndarray:
    face = np.zeros((220, 160, 4), np.uint8)
    cv2.rectangle(face, (4, 4), (155, 215), (232, 222, 196, 255), -1)
    cv2.rectangle(face, (4, 4), (155, 215), (200, 188, 160, 255), 5)
    return face


class GameVideo:
    """Bir oyunun videosu: ``truth`` (bölgeler, kurulum, olaylar) ve ``frames()`` üreteci."""

    def __init__(
        self,
        faces: dict[str, np.ndarray],
        deal_seed: int,
        starting_seat: int,
        seed: int,
        set_name: str,
        lighting: str | None = None,
        bots: str = "enginev2",
    ) -> None:
        import okey_engine as oe

        self.faces = faces
        self.seed = seed
        rng = random.Random(f"gamevideo/{seed}")
        self.lighting = lighting or rng.choice(list(augment.LIGHTINGS))

        game = oe.Game(None, deal_seed, starting_seat, 1000)
        players = [oe.make_bot(bots) for _ in range(4)]
        rngs = oe.seat_rngs(seed)
        while not game.finished:
            s = game.turn_seat
            game.apply(s, players[s].act(game.observe(s, True), rngs[s]))
        events = truth_events(game.log())
        hand = [int(t) for t in game.initial_hands()[0]]
        self.gosterge = int(game.gosterge)

        # sabit sahne: masa, ıstaka, deste; tek perspektif
        self.static = compose.table_background(rng, W, H)
        compose._draw_rack(
            self.static, rng, _RACK_X0, _RACK_Y0, W - _RACK_X0, _RACK_Y0 + TILE_H * 2.3, TILE_H
        )
        back, ids = _back_face(), np.full((H, W), -1, np.int32)
        for i in range(3):
            compose.paste_tile(
                self.static, ids, back, 0, (DESTE[0] + i * 2, DESTE[1] - i * 3), TILE_H, -4 + i * 3
            )
        self.m = augment.random_homography(rng, W, H, strength=rng.uniform(0.0, 0.04))
        self.photo_seed = rng.randrange(2**31)
        self.shadow = rng.random() < 0.4
        self.blur = rng.random() < 0.3
        self.skin = np.array(rng.choice(compose.SKIN), float) * rng.uniform(0.85, 1.1)

        slots: list[tuple[int, float] | None] = [None] * (2 * SLOTS)
        free = rng.sample(range(2 * SLOTS), len(hand))
        for tile, slot in zip(hand, free, strict=True):
            slots[slot] = (tile, rng.uniform(-1.5, 1.5))
        self.initial = _State(slots, [[], [], [], []])
        self.script, timed = self._build_script(rng, events)

        self.truth = {
            "set": set_name,
            "deal_seed": deal_seed,
            "starting_seat": starting_seat,
            "seed": seed,
            "bots": bots,
            "w": W,
            "h": H,
            "frame_ms": FRAME_MS,
            "lighting": self.lighting,
            "zones": self._zones(rng),
            "gosterge": self.gosterge,
            "hand": hand,
            "start_t": self.start_frame * FRAME_MS,
            "events": [
                {"type": t, "seat": s, "tile": tile, "t": f * FRAME_MS} for (t, s, tile), f in timed
            ],
            "frames": len(self.script),
            "outcome": str(game.result.outcome),
            "rack_truth": self._rack_truth(),
        }

    # --- senaryo ----------------------------------------------------------------------------

    def _build_script(self, rng: random.Random, events: list[tuple[int, int, int]]):
        """Kare listesi: (el ucu ya da None, uygulanacak değişiklik ya da None).

        Değişiklikler: ("pile+", k, taş, dx, dy, açı), ("pile-", k), ("rack+", yuva, taş, açı),
        ("rack-", yuva).
        """
        script: list[tuple[tuple, tuple | None]] = []
        rack = [s[0] if s else None for s in self.initial.rack]
        timed: list[tuple[tuple[int, int, int], int]] = []
        pending: list[tuple[int, int, int]] = []

        def rest(n: int) -> None:
            for _ in range(n):
                script.append((None, None))
            if pending and n > 0:
                first_free = len(script) - n
                timed.extend((e, first_free) for e in pending)
                pending.clear()

        def path(seat: int, stops: list[tuple[tuple[float, float], tuple | None]]) -> None:
            pos = _HAND_EDGE[seat]
            for target, op in stops:
                n = rng.randint(2, 3)
                for i in range(1, n + 1):
                    f = i / n
                    tip = (pos[0] + (target[0] - pos[0]) * f, pos[1] + (target[1] - pos[1]) * f)
                    script.append(((seat, tip), op if i == n else None))
                pos = target
            for i in (1, 2):  # geri çekil
                f = i / 2
                edge = _HAND_EDGE[seat]
                tip = (pos[0] + (edge[0] - pos[0]) * f, pos[1] + (edge[1] - pos[1]) * f)
                script.append(((seat, tip), None))

        def pile_add(seat: int, tile: int) -> tuple:
            far = seat in (1, 2) and rng.random() < 0.5
            angle = (180.0 if far else 0.0) + rng.uniform(-10, 10)
            return ("pile+", seat, tile, rng.uniform(-4, 4), rng.uniform(-4, 4), angle)

        def free_slot() -> int:
            return rng.choice([i for i, t in enumerate(rack) if t is None])

        rest(rng.randint(10, 14))
        self.start_frame = len(script) - 1
        i = 0
        while i < len(events):
            typ, seat, tile = events[i]
            nxt = events[i + 1] if i + 1 < len(events) else None
            merge = nxt is not None and nxt[0] == DISCARD and nxt[1] == seat and seat != 0
            merge = merge and rng.random() < 0.5
            if seat == 0:
                if typ == DISCARD:
                    rest(rng.randint(4, 16))  # düşünme
                    slot = rack.index(tile)
                    rack[slot] = None
                    path(
                        0,
                        [
                            (_slot_center(slot), ("rack-", slot)),
                            (PILE_CENTERS[0], pile_add(0, tile)),
                        ],
                    )
                else:
                    slot = free_slot()
                    rack[slot] = tile
                    src = DESTE if typ == DRAW else PILE_CENTERS[3]
                    src_op = None if typ == DRAW else ("pile-", 3)
                    put = ("rack+", slot, tile, rng.uniform(-1.5, 1.5))
                    path(0, [(src, src_op), (_slot_center(slot), put)])
                pending.append(events[i])
            else:
                stops: list = []
                if typ == DRAW:
                    stops.append((DESTE, None))
                elif typ == TAKE:
                    stops.append((PILE_CENTERS[(seat + 3) % 4], ("pile-", (seat + 3) % 4)))
                else:
                    stops.append((PILE_CENTERS[seat], pile_add(seat, tile)))
                pending.append(events[i])
                if merge:
                    stops.append((PILE_CENTERS[seat], pile_add(seat, nxt[2])))
                    pending.append(nxt)
                    i += 1
                path(seat, stops)
            i += 1
            last = typ == DISCARD or merge
            rest(rng.randint(3, 12) if last else rng.randint(1, 6))
        rest(4)
        return script, timed

    def _zones(self, rng: random.Random) -> dict[str, list[list[float]]]:
        """Bölge dörtgenleri (normalize), kullanıcının işaretlemesi gibi biraz kaba."""

        def rect(x0, y0, x1, y1):
            q = np.array([[x0, y0], [x1, y0], [x1, y1], [x0, y1]], float)
            q += np.array([[rng.uniform(-4, 4), rng.uniform(-4, 4)] for _ in range(4)])
            q = augment.warp_points(self.m, q)
            q[:, 0] = np.clip(q[:, 0] / W, 0, 1)
            q[:, 1] = np.clip(q[:, 1] / H, 0, 1)
            return [[round(float(x), 4), round(float(y), 4)] for x, y in q]

        zones = {
            "istaka": rect(
                _RACK_X0 - 4, _RACK_Y0 - 6, W - _RACK_X0 + 4, _RACK_Y0 + TILE_H * 2.3 + 4
            ),
            "deste": rect(DESTE[0] - 45, DESTE[1] - 50, GOSTERGE[0] + 40, GOSTERGE[1] + 45),
        }
        for k, (cx, cy) in enumerate(PILE_CENTERS):
            zones[f"atik_{k}"] = rect(cx - TILE_H, cy - TILE_H, cx + TILE_H, cy + TILE_H)
        return zones

    # --- çizim ------------------------------------------------------------------------------

    def frames(self, render: bool = True) -> Iterator[Frame]:
        """Kareler sırayla; ``render=False`` görüntüsüz (el ve yığın bilgisi, testler için)."""
        st = _State(list(self.initial.rack), [[], [], [], []])
        for idx, (hand, op) in enumerate(self.script):
            if op is not None:
                self._apply(st, op)
            if render:
                yield self._render(idx, st, hand)
            else:
                mask = None if hand is None else self._hand_mask(*hand)
                yield Frame(idx * FRAME_MS, None, mask is not None, self._tops(st))

    @staticmethod
    def _apply(st: _State, op: tuple) -> None:
        kind = op[0]
        if kind == "pile+":
            st.piles[op[1]].append(op[2:])
        elif kind == "pile-":
            st.piles[op[1]].pop()
        elif kind == "rack+":
            st.rack[op[1]] = (op[2], op[3])
        elif kind == "rack-":
            st.rack[op[1]] = None

    def _render(self, idx: int, st: _State, hand) -> Frame:
        canvas = self.static.copy()
        ids = np.full((H, W), -1, np.int32)
        for slot, entry in enumerate(st.rack):
            if entry is not None:
                tile, angle = entry
                compose.paste_tile(
                    canvas, ids, self.faces[face_key(tile)], 0, _slot_center(slot), TILE_H, angle
                )
        for k, pile in enumerate(st.piles):
            for tile, dx, dy, angle in pile:
                c = (PILE_CENTERS[k][0] + dx, PILE_CENTERS[k][1] + dy)
                compose.paste_tile(canvas, ids, self.faces[face_key(tile)], 0, c, TILE_H, angle)
        compose.paste_tile(canvas, ids, self.faces[face_key(self.gosterge)], 0, GOSTERGE, TILE_H, 3)
        mask = None if hand is None else self._hand_mask(*hand)
        if mask is not None:
            soft = cv2.GaussianBlur(mask, (5, 5), 0).astype(np.float32)[..., None] / 255.0
            canvas[:] = (self.skin[None, None, :] * soft + canvas * (1 - soft)).astype(np.uint8)

        img = cv2.warpPerspective(canvas, self.m, (W, H), borderMode=cv2.BORDER_REFLECT)
        game_rng = random.Random(self.photo_seed)
        img = augment.apply_lighting(img, self.lighting, game_rng)
        if self.shadow:
            img = augment.add_shadow(img, game_rng)
        if self.blur:
            img = augment.blur(img, game_rng)
        frame_rng = random.Random(f"{self.photo_seed}/{idx}")
        img = augment.add_noise(img, frame_rng)
        img = augment.jpeg(img, frame_rng.randint(70, 92))
        return Frame(idx * FRAME_MS, img, mask is not None, self._tops(st))

    def _rack_truth(self) -> list[dict]:
        """Istaka her değişince dolu yuvalar: ``[cx, cy, taş]`` (normalize görüntü merkezi)."""
        st = _State(list(self.initial.rack), [[], [], [], []])
        out: list[dict] = []
        last = None
        for idx, (_, op) in enumerate(self.script):
            if op is not None:
                self._apply(st, op)
            key = [(slot, e[0]) for slot, e in enumerate(st.rack) if e is not None]
            if key == last:
                continue
            last = key
            pts = np.array([_slot_center(slot) for slot, _ in key], float).reshape(-1, 2)
            warped = augment.warp_points(self.m, pts) if len(key) else pts
            slots = [
                [round(float(x) / W, 4), round(float(y) / H, 4), int(tile)]
                for (x, y), (_, tile) in zip(warped, key, strict=True)
            ]
            out.append({"t": idx * FRAME_MS, "slots": slots})
        return out

    def _tops(self, st: _State) -> list[tuple[float, float] | None]:
        """Yığınların üst taşının görüntüdeki merkezi."""
        out: list[tuple[float, float] | None] = []
        for k, pile in enumerate(st.piles):
            if not pile:
                out.append(None)
                continue
            _, dx, dy, _ = pile[-1]
            c = np.array([[PILE_CENTERS[k][0] + dx, PILE_CENTERS[k][1] + dy]])
            x, y = augment.warp_points(self.m, c)[0]
            out.append((float(x), float(y)))
        return out

    def _hand_mask(self, seat: int, tip: tuple[float, float]) -> np.ndarray | None:
        """``seat`` kenarından ``tip`` noktasına uzanan elin maskesi; kadrajda yoksa None."""
        base = _HAND_EDGE[seat]
        scale = TILE_H * 1.15
        dx, dy = tip[0] - base[0], tip[1] - base[1]
        d = math.hypot(dx, dy) or 1.0
        ux, uy = dx / d, dy / d
        palm = (int(tip[0] - ux * scale * 0.7), int(tip[1] - uy * scale * 0.7))
        mask = np.zeros((H, W), np.uint8)
        cv2.line(mask, (int(base[0]), int(base[1])), palm, 255, int(scale * 0.9))
        direction = math.degrees(math.atan2(uy, ux))
        cv2.ellipse(mask, palm, (int(scale * 0.55), int(scale * 0.45)), direction, 0, 360, 255, -1)
        for off in (-0.36, -0.12, 0.12, 0.36):
            px = palm[0] + ux * scale * 0.35 - uy * scale * off
            py = palm[1] + uy * scale * 0.35 + ux * scale * off
            length = scale * (0.55 if off in (-0.36, 0.36) else 0.7)
            end = (int(px + ux * length), int(py + uy * length))
            cv2.line(mask, (int(px), int(py)), end, 255, max(3, int(scale * 0.16)))
        return mask if int((mask > 0).sum()) >= 50 else None
