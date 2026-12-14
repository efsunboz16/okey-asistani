"""Rakip modeli sinir ağı eğitimi (Faz 4B). Gerekenler: uv sync --group ml

Girdi: sim.datagen'in ürettiği kayıtlar (engine/include/okey/opponent_features.hpp).
Model: rakip başına MLP; çıktı 53 taş tipi için "elde en az bir kopya" olasılığı, eksik
sayısı sınıfı (0..6, 6 = 6 ve üstü) ve 53 taş tipi için "bu taşla bitebilir" (bitiren) olasılığı.
Kayıp: yalnızca kesin olmayan girdilerde ikili çapraz entropi + eksik sayısı için çapraz entropi
+ 14'lük ellerde bitiren taşlar için ikili çapraz entropi.

Çıktılar:
- engine/src/opponent_net_weights.cpp: C++ çıkarımı için gömülü ağırlıklar (üretilmiş dosya)
- <rapor>.json: test kümesinde log-loss (düzgün tabanla), kalibrasyon kutuları, top-k isabet

Kullanım:
    uv run --group ml python -m sim.ml.train_opponent --data data/opponent --epochs 12
"""

from __future__ import annotations

import argparse
import json
import math
import time
from pathlib import Path

import numpy as np
import torch
from torch import nn

NT = 53  # taş tipi
DEF_CLASSES = 7
WAIT_UNDEFINED = 255
WEIGHTS_CPP = Path("engine/src/opponent_net_weights.cpp")


def load(path: Path) -> dict[str, np.ndarray]:
    meta = json.loads(path.with_suffix(".json").read_text(encoding="utf-8"))
    rs, nf = meta["record_size"], meta["feature_count"]
    raw = np.fromfile(path.with_suffix(".bin"), dtype=np.uint8)
    rec = raw.reshape(-1, rs)
    return {
        "x": rec[:, :nf],
        "y": rec[:, nf : nf + NT],
        "m": rec[:, nf + NT : nf + 2 * NT],
        "d": rec[:, nf + 2 * NT],
        "w": rec[:, nf + 2 * NT + 1 : nf + 3 * NT + 1],
        "meta": meta,
    }


def uniform_probs(x: np.ndarray) -> np.ndarray:
    """Düzgün taban (C++ uniform_hold_probabilities ile aynı formül), yalnız özelliklerden.

    Görünmeyen her kopya gizli yuvalara (rakiplerin bilinmeyen taşları + deste) eşit
    dağılmış sayılır.
    Gizli yuva toplamı = görünmeyen kopya toplamı.
    """
    unseen = x[:, :NT].astype(np.float64)
    total = unseen.sum(axis=1, keepdims=True)
    scalars = x[:, 9 * NT :].astype(np.float64)
    hand_size, n_known = scalars[:, 4:5], scalars[:, 12:13]
    slots = hand_size - n_known
    none = np.ones_like(unseen)
    for i in range(2):
        factor = np.clip((total - slots - i) / np.maximum(total - i, 1.0), 0.0, 1.0)
        none = np.where(unseen > i, none * factor, none)
    return 1.0 - none


class OpponentNet(nn.Module):
    def __init__(self, n_in: int, hidden: int):
        super().__init__()
        self.body = nn.Sequential(
            nn.Linear(n_in, hidden), nn.ReLU(), nn.Linear(hidden, hidden), nn.ReLU()
        )
        self.head = nn.Linear(hidden, 2 * NT + DEF_CLASSES)

    def forward(self, x: torch.Tensor) -> tuple[torch.Tensor, torch.Tensor, torch.Tensor]:
        out = self.head(self.body(x))
        return out[:, :NT], out[:, NT : NT + DEF_CLASSES], out[:, NT + DEF_CLASSES :]


def bce(p: np.ndarray, y: np.ndarray) -> np.ndarray:
    p = np.clip(p, 1e-6, 1 - 1e-6)
    return -(y * np.log(p) + (1 - y) * np.log(1 - p))


def predict(model: nn.Module, x: np.ndarray, mean, std, device, batch=65536):
    model.eval()
    hold, defs, waits = [], [], []
    with torch.no_grad():
        for i in range(0, len(x), batch):
            xb = (torch.from_numpy(x[i : i + batch].astype(np.float32)).to(device) - mean) / std
            h, d, w = model(xb)
            hold.append(torch.sigmoid(h).cpu().numpy())
            defs.append(torch.softmax(d, dim=1).cpu().numpy())
            waits.append(torch.sigmoid(w).cpu().numpy())
    return np.concatenate(hold), np.concatenate(defs), np.concatenate(waits)


def auc(score: np.ndarray, label: np.ndarray) -> float:
    """ROC eğrisi altındaki alan (sıra istatistiği; eşitlikler göz ardı)."""
    order = np.argsort(score, kind="stable")
    ranks = np.empty(len(score), dtype=np.float64)
    ranks[order] = np.arange(1, len(score) + 1)
    pos = label.astype(bool)
    n_pos, n_neg = int(pos.sum()), int((~pos).sum())
    if n_pos == 0 or n_neg == 0:
        return float("nan")
    return float((ranks[pos].sum() - n_pos * (n_pos + 1) / 2) / (n_pos * n_neg))


def evaluate(model, data, mean, std, device) -> dict:
    p, dprob, wprob = predict(model, data["x"], mean, std, device)
    m = data["m"].astype(bool)
    y = data["y"].astype(np.float64)
    u = uniform_probs(data["x"])
    loss_m = bce(p, y)[m].mean()
    loss_u = bce(u, y)[m].mean()
    # Kalibrasyon: 10 kutu (tahmin ortalaması / gerçekleşen oran / sayı).
    bins = []
    pv, yv = p[m], y[m]
    edges = np.linspace(0, 1, 11)
    for lo, hi in zip(edges[:-1], edges[1:], strict=True):
        sel = (pv >= lo) & (pv < hi if hi < 1 else pv <= hi)
        if sel.any():
            bins.append(
                {
                    "lo": round(lo, 1),
                    "pred": float(pv[sel].mean()),
                    "freq": float(yv[sel].mean()),
                    "n": int(sel.sum()),
                }
            )
    ece = sum(b["n"] * abs(b["pred"] - b["freq"]) for b in bins) / max(1, sum(b["n"] for b in bins))

    # Top-k isabet: kesin olmayan tipler arasında en olası k tipin kaçı gerçekten elde.
    def topk(prob):
        masked = np.where(m, prob, -1.0)
        idx = np.argsort(-masked, axis=1)[:, :5]
        hit = np.take_along_axis(y, idx, axis=1)
        valid = np.take_along_axis(m, idx, axis=1)
        return float((hit * valid).sum() / valid.sum())

    d = data["d"].astype(np.int64)
    def_nll = float(-np.log(np.clip(dprob[np.arange(len(d)), d], 1e-9, 1)).mean())
    close_pred = dprob[:, :2].sum(axis=1)
    close_true = (d <= 1).astype(np.float64)
    # Bitiren taşlar: yalnız 14'lük eller ve gözlemcinin elindeki (atabileceği) tipler.
    wv = data["w"] != WAIT_UNDEFINED
    mine = data["x"][:, NT : 2 * NT] > 0
    sel = wv & mine
    wy = data["w"][sel].astype(np.float64)
    wp = wprob[sel]
    base = float(wy.mean()) if len(wy) else 0.0
    return {
        "records": int(len(y)),
        "entries": int(m.sum()),
        "logloss_model": float(loss_m),
        "logloss_uniform": float(loss_u),
        "ratio": float(loss_m / loss_u),
        "ece": float(ece),
        "calibration": bins,
        "top5_precision_model": topk(p),
        "top5_precision_uniform": topk(u),
        "deficiency_nll": def_nll,
        "deficiency_accuracy": float((dprob.argmax(axis=1) == d).mean()),
        "close_logloss_model": float(bce(close_pred, close_true).mean()),
        "close_base_rate": float(close_true.mean()),
        "wait_entries": int(sel.sum()),
        "wait_base_rate": base,
        "wait_logloss_model": float(bce(wp, wy).mean()),
        "wait_logloss_base": float(bce(np.full_like(wy, base), wy).mean()),
        "wait_auc": auc(wp, wy),
    }


def export_cpp(
    model: OpponentNet, mean: np.ndarray, std: np.ndarray, info: dict, golden_x: np.ndarray
) -> None:
    """Ağırlıkları C++ kaynağı olarak yazar (float32 bit desenleri, platformdan bağımsız)."""
    layers = [model.body[0], model.body[2], model.head]

    def arr(name: str, values: np.ndarray) -> str:
        bits = np.asarray(values, dtype=np.float32).ravel().view(np.uint32)
        lines = []
        for i in range(0, len(bits), 8):
            lines.append("    " + ", ".join(f"0x{b:08x}u" for b in bits[i : i + 8]) + ",")
        return f"const std::uint32_t {name}[] = {{\n" + "\n".join(lines) + "\n};\n"

    parts = [
        "// ÜRETİLMİŞ DOSYA: sim/ml/train_opponent.py yazar, elle düzenlemeyin.\n",
        f"// {json.dumps(info, ensure_ascii=False)}\n",
        '#include "okey/opponent_net.hpp"\n\nnamespace okey::opponent_net_data {\n\n',
        f"const int kInput = {mean.size};\nconst int kHidden = {layers[0].out_features};\n",
        f"const int kOutput = {layers[2].out_features};\n\n",
        arr("kMean", mean),
        arr("kInvStd", 1.0 / std),
    ]
    for i, layer in enumerate(layers):
        # PyTorch [out, in] düzeni olduğu gibi.
        parts.append(arr(f"kW{i}", layer.weight.detach().cpu().numpy()))
        parts.append(arr(f"kB{i}", layer.bias.detach().cpu().numpy()))
    # Altın örnekler: aynı girdiler için PyTorch çıktısı (float32).
    model.eval()
    with torch.no_grad():
        xb = (
            torch.from_numpy(golden_x.astype(np.float32)) - torch.from_numpy(mean)
        ) / torch.from_numpy(std)
        h, d, w = model(xb)
        golden_out = torch.cat(
            [torch.sigmoid(h), torch.softmax(d, dim=1), torch.sigmoid(w)], dim=1
        ).numpy()
    parts.append(f"\nconst int kGoldenCount = {len(golden_x)};\n")
    feats = ", ".join(str(int(v)) for v in golden_x.ravel())
    parts.append(f"const std::uint8_t kGoldenFeatures[] = {{{feats}}};\n")
    parts.append(arr("kGoldenOutput", golden_out))
    parts.append("\n}  // namespace okey::opponent_net_data\n")
    WEIGHTS_CPP.write_text("".join(parts), encoding="utf-8", newline="\n")


def main(argv: list[str] | None = None) -> None:
    ap = argparse.ArgumentParser(description="Rakip modeli eğitimi")
    ap.add_argument("--data", type=Path, default=Path("data/opponent"))
    ap.add_argument("--epochs", type=int, default=12)
    ap.add_argument("--hidden", type=int, default=128)
    ap.add_argument("--batch", type=int, default=4096)
    ap.add_argument("--lr", type=float, default=2e-3)
    ap.add_argument("--def-weight", type=float, default=0.2, help="eksik sayısı kaybının ağırlığı")
    ap.add_argument("--wait-weight", type=float, default=1.0, help="bitiren taş kaybının ağırlığı")
    ap.add_argument("--report", type=Path, default=Path("data/opponent/report.json"))
    ap.add_argument("--no-export", action="store_true")
    ap.add_argument("--seed", type=int, default=0)
    args = ap.parse_args(argv)

    torch.manual_seed(args.seed)
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    train, val, test = (load(args.data / n) for n in ("train", "val", "test"))
    n_in = train["x"].shape[1]
    print(
        f"cihaz {device}, eğitim {len(train['x']):,} kayıt, "
        f"doğrulama {len(val['x']):,}, test {len(test['x']):,}"
    )

    xf = train["x"].astype(np.float32)
    mean_np = xf.mean(axis=0)
    std_np = np.maximum(xf.std(axis=0), 1e-3)
    del xf
    mean = torch.from_numpy(mean_np).to(device)
    std = torch.from_numpy(std_np).to(device)

    # Eğitim kümesi GPU'ya sığar (uint8): her adımda yalnız dilim çevrilir.
    gx = torch.from_numpy(train["x"]).to(device)
    gy = torch.from_numpy(train["y"]).to(device)
    gm = torch.from_numpy(train["m"]).to(device)
    gd = torch.from_numpy(train["d"].astype(np.int64)).to(device)
    gw = torch.from_numpy(train["w"]).to(device)

    model = OpponentNet(n_in, args.hidden).to(device)
    opt = torch.optim.AdamW(model.parameters(), lr=args.lr, weight_decay=1e-4)
    steps_per_epoch = math.ceil(len(gx) / args.batch)
    sched = torch.optim.lr_scheduler.OneCycleLR(
        opt, max_lr=args.lr, total_steps=args.epochs * steps_per_epoch
    )
    bce_fn = nn.BCEWithLogitsLoss(reduction="none")
    ce_fn = nn.CrossEntropyLoss()

    best, best_state = float("inf"), None
    for epoch in range(args.epochs):
        model.train()
        t0 = time.perf_counter()
        perm = torch.randperm(len(gx), device=device)
        total = 0.0
        for i in range(steps_per_epoch):
            idx = perm[i * args.batch : (i + 1) * args.batch]
            xb = (gx[idx].float() - mean) / std
            mb = gm[idx].float()
            h, d, w = model(xb)
            hold_loss = (bce_fn(h, gy[idx].float()) * mb).sum() / mb.sum()
            wb = gw[idx]
            wm = (wb != WAIT_UNDEFINED).float()
            wait_loss = (bce_fn(w, (wb == 1).float()) * wm).sum() / wm.sum().clamp(min=1.0)
            loss = hold_loss + args.def_weight * ce_fn(d, gd[idx]) + args.wait_weight * wait_loss
            opt.zero_grad(set_to_none=True)
            loss.backward()
            opt.step()
            sched.step()
            total += hold_loss.item()
        v = evaluate(model, val, mean, std, device)
        print(
            f"dönem {epoch + 1}: eğitim {total / steps_per_epoch:.4f}  "
            f"doğrulama {v['logloss_model']:.4f} (düzgün {v['logloss_uniform']:.4f}, "
            f"oran {v['ratio']:.3f})  bitiren {v['wait_logloss_model']:.4f} "
            f"(taban {v['wait_logloss_base']:.4f}, AUC {v['wait_auc']:.3f})  "
            f"{time.perf_counter() - t0:.1f} sn"
        )
        score = (
            v["logloss_model"]
            + args.def_weight * v["deficiency_nll"]
            + args.wait_weight * v["wait_logloss_model"]
        )
        if score < best:
            best = score
            best_state = {k: t.detach().clone() for k, t in model.state_dict().items()}

    model.load_state_dict(best_state)
    report = {
        "hidden": args.hidden,
        "epochs": args.epochs,
        "train_records": int(len(train["x"])),
        "train_meta": train["meta"],
        "val": evaluate(model, val, mean, std, device),
        "test": evaluate(model, test, mean, std, device),
    }
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8")
    t = report["test"]
    print(
        f"test: model {t['logloss_model']:.4f}, düzgün {t['logloss_uniform']:.4f}, "
        f"oran {t['ratio']:.3f}, ECE {t['ece']:.4f}, top5 {t['top5_precision_model']:.3f} "
        f"(düzgün {t['top5_precision_uniform']:.3f}), bitiren AUC {t['wait_auc']:.3f}"
    )
    if not args.no_export:
        info = {
            "hidden": args.hidden,
            "epochs": args.epochs,
            "train_records": report["train_records"],
            "test_ratio": round(t["ratio"], 4),
            "test_wait_auc": round(t["wait_auc"], 4),
        }
        export_cpp(model.cpu(), mean_np, std_np, info, test["x"][:4])
        print(f"ağırlıklar yazıldı: {WEIGHTS_CPP}")


if __name__ == "__main__":
    main()
