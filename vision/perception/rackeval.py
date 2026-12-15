"""Istaka okuma ölçümü: tek kare ve zamansal oylama (proje planı Faz 9 kabul kriterleri).

Istaka bir karede doğru okunmuş sayılır, eğer:
- her gerçek taş IoU ≥ 0,5 ile bulunmuş,
- her biri doğru sınıflanmış (sayı, renk ve yön),
- fazladan ``tas`` kutusu yok.

Zamansal oylamada taş başına çoğunluk etiketi alınır. Fazladan kutu karelerin çoğunda varsa ıstaka
yanlış sayılır.
"""

from __future__ import annotations

from collections import Counter
from dataclasses import replace

from vision.dataset import Box
from vision.schema import TileLabel

IOU = 0.5

Pred = tuple[tuple[float, float, float, float], TileLabel]


def iou(a, b) -> float:
    ax, ay, aw, ah = a
    bx, by, bw, bh = b
    iw = max(0.0, min(ax + aw, bx + bw) - max(ax, bx))
    ih = max(0.0, min(ay + ah, by + bh) - max(ay, by))
    inter = iw * ih
    union = aw * ah + bw * bh - inter
    return inter / union if union > 0 else 0.0


def _tiles(gt: list[Box]) -> list[Box]:
    return [b for b in gt if b.cls == "tas"]


def match(
    gt: list[Box], preds: list[Pred], thr: float = IOU
) -> tuple[dict[int, int], list[int], list[int]]:
    """Açgözlü IoU eşlemesi: (gerçek→tahmin, kaçırılan gerçekler, fazladan tahminler)."""
    tiles = _tiles(gt)
    cands = sorted(
        ((iou(g.bbox, p[0]), gi, pi) for gi, g in enumerate(tiles) for pi, p in enumerate(preds)),
        reverse=True,
    )
    pairs, used = {}, set()
    for v, gi, pi in cands:
        if v < thr:
            break
        if gi in pairs or pi in used:
            continue
        pairs[gi] = pi
        used.add(pi)
    missed = [gi for gi in range(len(tiles)) if gi not in pairs]
    extra = [pi for pi in range(len(preds)) if pi not in used]
    return pairs, missed, extra


EDGE = 2  # px: kutu kadraj kenarına bu kadar yakınsa kenara değiyor sayılır


def touches_edge(box, size: tuple[int, int], margin: float = EDGE) -> bool:
    x, y, w, h = box
    return x <= margin or y <= margin or x + w >= size[0] - margin or y + h >= size[1] - margin


def frame_labels(
    gt: list[Box], preds: list[Pred], size: tuple[int, int] | None = None
) -> tuple[list[TileLabel | None], int]:
    """Her gerçek taş için tahmin edilen etiket (bulunamadıysa None) ve fazladan kutu sayısı.

    ``size`` (G, Y) verilirse kadraj kenarına değen eşleşmemiş kutular fazla sayılmaz: kadrajın
    kestiği taş, görünür kısmı %40'ın altındaysa etikete girmez ama görüntüde vardır (yok sayılan
    bölge). Uygulama da kenara değen taşı okumaz; ıstakayı kadraja tam almayı ister.
    """
    pairs, _, extra = match(gt, preds)
    if size is not None:
        extra = [e for e in extra if not touches_edge(preds[e][0], size)]
    n = len(_tiles(gt))
    return [preds[pairs[i]][1] if i in pairs else None for i in range(n)], len(extra)


def game_view(labels: list[TileLabel | None]) -> list[TileLabel | None]:
    """Oyun bilgisi: sayı, renk, sahte. Yön oyunda anlam taşımaz."""
    return [None if lab is None else replace(lab, yon=None) for lab in labels]


def rack_ok(gt: list[Box], labels: list[TileLabel | None], extra: int, yon: bool = True) -> bool:
    truth = [g.label for g in _tiles(gt)]
    if not yon:
        truth, labels = game_view(truth), game_view(labels)
    return extra == 0 and all(p == g for p, g in zip(labels, truth, strict=True))


def vote(frames: list[tuple[list[TileLabel | None], int]]) -> tuple[list[TileLabel | None], int]:
    n = len(frames[0][0])
    labels = []
    for i in range(n):
        top = Counter(f[0][i] for f in frames).most_common()
        best, count = top[0]
        tie = len(top) > 1 and top[1][1] == count
        labels.append(None if tie else best)
    extra_frames = sum(1 for f in frames if f[1] > 0)
    return labels, int(extra_frames * 2 > len(frames))
