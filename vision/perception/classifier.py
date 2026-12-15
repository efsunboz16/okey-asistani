"""Taş sınıflandırıcı: MobileNetV3-small omurga, üç başlık (sayı, renk, yön).

    python -m vision.perception.classifier train [--epochs 25]   # -> data/models/classifier.pt
    python -m vision.perception.classifier eval                  # test bölmesi, alt gruplar

Giriş: beyaz dengesi normalize edilmiş 64×96 kırpıntı (``preprocess``). Bilinmeyen etiket (-1)
kayba katılmaz. Eğitimde %50 olasılıkla 180° döndürülür; yön biliniyorsa tersine çevrilir.
Her başlığın sıcaklığı val bölmesinde ayarlanır ve modelle birlikte saklanır.
"""

from __future__ import annotations

import argparse
import json
import random
import time
from collections import Counter, defaultdict
from pathlib import Path

import cv2
import numpy as np
import torch
import torch.nn.functional as F
from PIL import Image
from torch import nn

from vision.dataset import DATA
from vision.perception.normalize import white_balance
from vision.schema import COLORS, HEADS, NUMBER_CLASSES, ORIENTATIONS, TileLabel

INPUT_W, INPUT_H = 64, 96
MEAN = np.array([0.485, 0.456, 0.406], np.float32)
STD = np.array([0.229, 0.224, 0.225], np.float32)
HEAD_NAMES = tuple(HEADS)  # ("sayi", "renk", "yon")
MODEL_PATH = DATA / "models" / "classifier.pt"


def targets(label: dict) -> tuple[int, int, int]:
    t = TileLabel.from_dict(label)
    return tuple(t.index(h) for h in HEAD_NAMES)


def rotate180(img: np.ndarray, y: tuple[int, int, int]) -> tuple[np.ndarray, tuple[int, int, int]]:
    s, r, o = y
    return img[::-1, ::-1].copy(), (s, r, 1 - o if o >= 0 else o)


def prepare(crop: np.ndarray) -> np.ndarray:
    """RGB uint8 kırpıntı -> beyaz dengeli, INPUT_H × INPUT_W uint8 HWC (telefondaki adım)."""
    return cv2.resize(white_balance(crop), (INPUT_W, INPUT_H), interpolation=cv2.INTER_AREA)


def preprocess(crop: np.ndarray) -> np.ndarray:
    """RGB uint8 kırpıntı -> normalize CHW float32 (INPUT_H × INPUT_W)."""
    x = (prepare(crop).astype(np.float32) / 255.0 - MEAN) / STD
    return np.ascontiguousarray(x.transpose(2, 0, 1))


class TileClassifier(nn.Module):
    def __init__(self, pretrained: bool = True) -> None:
        super().__init__()
        from torchvision.models import MobileNet_V3_Small_Weights, mobilenet_v3_small

        weights = MobileNet_V3_Small_Weights.IMAGENET1K_V1 if pretrained else None
        self.features = mobilenet_v3_small(weights=weights).features
        self.pool = nn.AdaptiveAvgPool2d(1)
        self.neck = nn.Sequential(nn.Linear(576, 256), nn.Hardswish(), nn.Dropout(0.2))
        self.sayi = nn.Linear(256, len(NUMBER_CLASSES))
        self.renk = nn.Linear(256, len(COLORS))
        self.yon = nn.Linear(256, len(ORIENTATIONS))

    def forward(self, x: torch.Tensor) -> tuple[torch.Tensor, torch.Tensor, torch.Tensor]:
        z = self.neck(self.pool(self.features(x)).flatten(1))
        return self.sayi(z), self.renk(z), self.yon(z)


def loss(logits, y: torch.Tensor) -> torch.Tensor:
    total = logits[0].new_zeros(())
    for k, lg in enumerate(logits):
        t = y[:, k]
        if (t >= 0).any():
            total = total + F.cross_entropy(lg, t, ignore_index=-1)
    return total


def fit_temperature(logits: torch.Tensor, labels: torch.Tensor) -> float:
    """Val NLL'sini en aza indiren sıcaklık (log uzayında LBFGS)."""
    logits, labels = logits.detach().float(), labels.detach()
    log_t = torch.zeros(1, requires_grad=True)
    opt = torch.optim.LBFGS([log_t], lr=0.1, max_iter=200)

    def closure():
        opt.zero_grad()
        nll = F.cross_entropy(logits / log_t.exp(), labels)
        nll.backward()
        return nll

    opt.step(closure)
    return float(log_t.detach().exp().clamp(0.05, 20.0))


def decode(
    logits, temps: tuple[float, float, float] = (1.0, 1.0, 1.0)
) -> list[tuple[TileLabel, dict]]:
    probs = [F.softmax(lg.float() / t, dim=1) for lg, t in zip(logits, temps, strict=True)]
    out = []
    for i in range(probs[0].shape[0]):
        idx = [int(p[i].argmax()) for p in probs]
        conf = {h: float(p[i, j]) for h, p, j in zip(HEAD_NAMES, probs, idx, strict=True)}
        sayi = NUMBER_CLASSES[idx[0]]
        renk = None if sayi == "sahte" else COLORS[idx[1]]
        out.append((TileLabel(sayi, renk, ORIENTATIONS[idx[2]]), conf))
    return out


# --- veri --------------------------------------------------------------------------------------


def _augment(img: np.ndarray, rng: random.Random) -> np.ndarray:
    h, w = img.shape[:2]
    if rng.random() < 0.8:  # afin: küçük döndürme, ölçek, kaydırma
        # ±40° denendi (v2): gerçek takımda %96,97 -> %95,68 düştü; küçük açı tutuldu (ADR 0010).
        angle = rng.uniform(-8, 8)
        m = cv2.getRotationMatrix2D((w / 2, h / 2), angle, rng.uniform(0.9, 1.1))
        m[:, 2] += (rng.uniform(-0.06, 0.06) * w, rng.uniform(-0.06, 0.06) * h)
        img = cv2.warpAffine(img, m, (w, h), borderMode=cv2.BORDER_REPLICATE)
    x = img.astype(np.float32)
    if rng.random() < 0.8:  # ışık: kanal kazancı, parlaklık, gama
        x *= np.array([rng.uniform(0.8, 1.2) for _ in range(3)], np.float32) * rng.uniform(0.6, 1.3)
        x = 255.0 * (np.clip(x, 0, 255) / 255.0) ** rng.uniform(0.8, 1.25)
    if rng.random() < 0.3:
        k = rng.choice([3, 5])
        x = cv2.GaussianBlur(x, (k, k), 0)
    if rng.random() < 0.3:
        x += np.random.default_rng(rng.randrange(2**31)).normal(0, rng.uniform(2, 8), x.shape)
    return np.clip(x, 0, 255).astype(np.uint8)


class CropDataset(torch.utils.data.Dataset):
    def __init__(self, rows: list[dict], root: Path, train: bool) -> None:
        self.rows, self.root, self.train = rows, root, train

    def __len__(self) -> int:
        return len(self.rows)

    def __getitem__(self, i: int):
        row = self.rows[i]
        img = np.asarray(Image.open(self.root / row["path"]).convert("RGB"))
        y = targets(row["label"])
        if self.train:
            rng = random.Random()
            img = _augment(img, rng)
            if rng.random() < 0.5:
                img, y = rotate180(img, y)
        return torch.from_numpy(preprocess(img)), torch.tensor(y)


def load_rows(root: Path = DATA / "crops") -> list[dict]:
    with open(root / "crops.jsonl", encoding="utf-8") as fh:
        return [json.loads(line) for line in fh if line.strip()]


def _group(row: dict, holdout: dict) -> str:
    if row["set"] in holdout["sets"]:
        return f"set:{row['set']}"
    if row["lighting"] in holdout["lightings"]:
        return f"isik:{row['lighting']}"
    return "diger"


# --- eğitim ve değerlendirme ---------------------------------------------------------------------


@torch.no_grad()
def predict_logits(model: nn.Module, loader, device) -> tuple[list[torch.Tensor], torch.Tensor]:
    model.eval()
    outs, ys = [[], [], []], []
    for x, y in loader:
        with torch.autocast(device.type, enabled=device.type == "cuda"):
            lg = model(x.to(device, non_blocking=True))
        for k in range(3):
            outs[k].append(lg[k].float().cpu())
        ys.append(y)
    return [torch.cat(o) for o in outs], torch.cat(ys)


def train(
    epochs: int = 25, batch: int = 256, lr: float = 2e-3, real_weight: float = 3.0, workers: int = 6
) -> Path:
    torch.manual_seed(0)
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    root = DATA / "crops"
    rows = load_rows(root)
    tr = [r for r in rows if r["split"] == "train"]
    va = [r for r in rows if r["split"] == "val"]
    weights = [real_weight if r["real"] else 1.0 for r in tr]
    sampler = torch.utils.data.WeightedRandomSampler(weights, num_samples=len(tr), replacement=True)
    dl_tr = torch.utils.data.DataLoader(
        CropDataset(tr, root, True),
        batch,
        sampler=sampler,
        num_workers=workers,
        pin_memory=True,
        persistent_workers=True,
        drop_last=True,
    )
    dl_va = torch.utils.data.DataLoader(CropDataset(va, root, False), 512, num_workers=workers)
    model = TileClassifier(pretrained=True).to(device)
    opt = torch.optim.AdamW(model.parameters(), lr=lr, weight_decay=1e-4)
    sched = torch.optim.lr_scheduler.OneCycleLR(
        opt, lr, total_steps=epochs * len(dl_tr), pct_start=0.15
    )
    scaler = torch.amp.GradScaler(enabled=device.type == "cuda")
    best, best_state = -1.0, None
    for ep in range(epochs):
        model.train()
        t0, run = time.time(), 0.0
        for x, y in dl_tr:
            x, y = x.to(device, non_blocking=True), y.to(device, non_blocking=True)
            with torch.autocast(device.type, enabled=device.type == "cuda"):
                lg = model(x)
            ls = loss([g.float() for g in lg], y)
            opt.zero_grad(set_to_none=True)
            scaler.scale(ls).backward()
            scaler.step(opt)
            scaler.update()
            sched.step()
            run += ls.item()
        logits, ys = predict_logits(model, dl_va, device)
        acc = tile_accuracy(logits, ys)
        print(
            f"epoch {ep + 1}/{epochs} kayıp {run / len(dl_tr):.4f} val taş {acc:.4%} "
            f"({time.time() - t0:.0f} sn)",
            flush=True,
        )
        if acc >= best:
            best, best_state = (
                acc,
                {k: v.detach().cpu().clone() for k, v in model.state_dict().items()},
            )
    model.load_state_dict(best_state)
    logits, ys = predict_logits(model, dl_va, device)
    temps = []
    for k in range(3):
        m = ys[:, k] >= 0
        temps.append(fit_temperature(logits[k][m], ys[m, k]) if m.any() else 1.0)
    MODEL_PATH.parent.mkdir(parents=True, exist_ok=True)
    torch.save({"state": best_state, "temps": temps, "val_tile_acc": best}, MODEL_PATH)
    print(f"en iyi val taş doğruluğu {best:.4%}; sıcaklıklar {temps} -> {MODEL_PATH}")
    return MODEL_PATH


def tile_correct(logits, ys: torch.Tensor) -> torch.Tensor:
    """Taş doğru: sayı doğru ve (sahte değilse) renk doğru. Sayısı bilinmeyen satır sayılmaz."""
    s_ok = logits[0].argmax(1) == ys[:, 0]
    r_ok = (logits[1].argmax(1) == ys[:, 1]) | (ys[:, 1] < 0)
    return s_ok & r_ok


def tile_accuracy(logits, ys: torch.Tensor) -> float:
    m = ys[:, 0] >= 0
    return float(tile_correct(logits, ys)[m].float().mean())


def load_model(path: Path = MODEL_PATH, device: str = "cpu") -> tuple[TileClassifier, list[float]]:
    ckpt = torch.load(path, map_location=device)
    model = TileClassifier(pretrained=False)
    model.load_state_dict(ckpt["state"])
    return model.to(device).eval(), ckpt["temps"]


def evaluate(split: str = "test", workers: int = 6) -> dict:
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    root = DATA / "crops"
    holdout = json.loads((root / "holdout.json").read_text(encoding="utf-8"))
    rows = [r for r in load_rows(root) if r["split"] == split]
    model, temps = load_model(device=str(device))
    dl = torch.utils.data.DataLoader(CropDataset(rows, root, False), 512, num_workers=workers)
    logits, ys = predict_logits(model, dl, device)
    ok = tile_correct(logits, ys)
    yon_pred = logits[2].argmax(1)
    groups = defaultdict(list)
    for i, r in enumerate(rows):
        groups[_group(r, holdout)].append(i)
        groups["gercek" if r["real"] else "sentetik"].append(i)
        groups["tumu"].append(i)
    report = {}
    for g, idx in sorted(groups.items()):
        idx_t = torch.tensor(idx)
        yk = ys[idx_t, 2] >= 0
        report[g] = {
            "n": len(idx),
            "tas": float(ok[idx_t].float().mean()),
            "yon": float((yon_pred[idx_t] == ys[idx_t, 2])[yk].float().mean())
            if yk.any()
            else None,
            "yon_n": int(yk.sum()),
        }
    # en sık karışan çiftler (taş kimliği: renk-sayı)
    confusions = Counter()
    pred = decode(logits, tuple(temps))
    for i in torch.nonzero(~ok).flatten().tolist():
        truth = TileLabel.from_dict(rows[i]["label"])
        p = pred[i][0]
        confusions[(f"{truth.renk or ''}-{truth.sayi}", f"{p.renk or ''}-{p.sayi}")] += 1
    report["karisan"] = [
        {"gercek": a, "tahmin": b, "n": n} for (a, b), n in confusions.most_common(15)
    ]
    # kalibrasyon: güven kovalarında doğruluk (sayı başlığı)
    conf = torch.tensor([c["sayi"] for _, c in pred])
    m = ys[:, 0] >= 0
    s_ok = logits[0].argmax(1) == ys[:, 0]
    report["kalibrasyon"] = []
    for lo, hi in ((0, 0.9), (0.9, 0.99), (0.99, 0.999), (0.999, 1.01)):
        b = m & (conf >= lo) & (conf < hi)
        if b.any():
            report["kalibrasyon"].append(
                {
                    "aralik": [lo, min(hi, 1.0)],
                    "n": int(b.sum()),
                    "dogruluk": float(s_ok[b].float().mean()),
                }
            )
    return report


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    t = sub.add_parser("train")
    t.add_argument("--epochs", type=int, default=25)
    t.add_argument("--batch", type=int, default=256)
    e = sub.add_parser("eval")
    e.add_argument("--split", default="test")
    args = p.parse_args(argv)
    if args.cmd == "train":
        train(args.epochs, args.batch)
    else:
        report = evaluate(args.split)
        out = DATA / "models" / f"classifier-{args.split}.json"
        out.write_text(json.dumps(report, indent=1, ensure_ascii=False), encoding="utf-8")
        print(json.dumps(report, indent=1, ensure_ascii=False))


if __name__ == "__main__":
    main()
