"""Dışa aktarım: INT8 TFLite (ADR 0010) ve niceleme sonrası ölçüm.

    python -m vision.perception.export classifier   # torch -> ONNX -> TFLite (onnx2tf, INT8)
    python -m vision.perception.export detector     # Ultralytics -> TFLite INT8
    python -m vision.perception.export eval         # INT8 doğruluğu ve masaüstü gecikmesi

Sınıflandırıcının TFLite girdisi NHWC ``[1, 96, 64, 3]`` float32'dir: beyaz dengeli, /255 ve
ImageNet ortalama/std ile normalize edilmiş. İçi INT8'dir; giriş ve çıkış float kalır. Çıkışlar
``sayi``, ``renk`` ve ``yon`` adlarını taşır.
"""

from __future__ import annotations

import argparse
import json
import random
import shutil
import statistics
import time
from pathlib import Path

import numpy as np

from vision.dataset import DATA
from vision.perception import classifier

MODELS = DATA / "models"
CLS_ONNX = MODELS / "classifier.onnx"
CLS_TFLITE = MODELS / "classifier.tflite"
DET_TFLITE = MODELS / "detector.tflite"
# Uygulamaya giden niceleme türevleri (onnx2tf dosya adı son ekleri), ölçerek seçildi (ADR 0010):
# tam INT8 iki modelde de çöküyor (ilk katmanlardaki geniş aktivasyon aralığı): sınıflandırıcı
# %21 doğruluk, dedektör kesinlik ~0,45. Sınıflandırıcıda float16, dedektörde dinamik aralık
# (INT8 ağırlık, çalışma anında nicelenen aktivasyon) torch ile aynı doğrulukta.
CLS_VARIANT = "float16"
DET_VARIANT = "dynamic_range_quant"
CALIB = 400


def classifier_onnx(model, path: Path = CLS_ONNX) -> Path:
    import torch

    path.parent.mkdir(parents=True, exist_ok=True)
    x = torch.zeros(1, 3, classifier.INPUT_H, classifier.INPUT_W)
    torch.onnx.export(
        model.eval().cpu(),
        (x,),
        str(path),
        input_names=["image"],
        output_names=["sayi", "renk", "yon"],
        opset_version=17,
        dynamo=False,
    )
    return path


def calibration_array(crops: list[np.ndarray]) -> np.ndarray:
    return np.stack([classifier.prepare(c) for c in crops]).astype(np.float32) / 255.0


def _calibration_crops(n: int = CALIB) -> list[np.ndarray]:
    from PIL import Image

    rows = [r for r in classifier.load_rows() if r["split"] == "train"]
    random.Random(0).shuffle(rows)
    return [np.asarray(Image.open(DATA / "crops" / r["path"]).convert("RGB")) for r in rows[:n]]


def _offline_sample(work: Path, images: np.ndarray) -> None:
    """onnx2tf sabit batch'li görüntü girişlerinde çıktı denetimi için çalışma klasöründe bu adlı
    bir örnek arar; yoksa GitHub'dan indirir. Ağa çıkmasın diye kendi görüntülerimizden yazılır.
    Dönüşüm ``contextlib.chdir(work)`` içinde çağrılmalıdır."""
    import cv2

    np.save(
        work / "calibration_image_sample_data_20x128x128x3_float32.npy",
        np.stack([cv2.resize(x, (128, 128), interpolation=cv2.INTER_AREA) for x in images[:20]]),
    )


def fold_dead_se(model, x) -> list[str]:
    """``x`` üzerinde ilk katmanı (ReLU sonrası) hep sıfır veren sıkıştır-uyar bloklarını sabit
    kanal katsayısıyla değiştirir; değiştirilen modül adlarını döndürür.

    Ölü blok her girdiye ``hardsigmoid(fc2.bias)`` uygular. INT8 niceleyici bu hep-sıfır ara
    çıktıya ~1e-8 ölçek verir; XNNPACK bu ölçek oranını reddeder (> 256) ve model telefonda
    hızlandırıcıyla açılmaz. Sabit çarpan aynı sonucu verir ve sorunlu tensörü kaldırır.
    """
    import torch
    from torchvision.ops.misc import SqueezeExcitation

    class ConstScale(torch.nn.Module):
        def __init__(self, scale: torch.Tensor) -> None:
            super().__init__()
            self.register_buffer("scale", scale.reshape(1, -1, 1, 1))

        def forward(self, t):
            return t * self.scale

    peaks: dict[str, float] = {}
    hooks = []
    for name, m in model.named_modules():
        if isinstance(m, SqueezeExcitation):
            hooks.append(
                m.activation.register_forward_hook(
                    lambda _m, _i, o, name=name: peaks.__setitem__(
                        name, max(peaks.get(name, 0.0), float(o.max()))
                    )
                )
            )
    with torch.no_grad():
        model(x)
    for h in hooks:
        h.remove()
    dead = [n for n, v in peaks.items() if v <= 0.0]
    for name in dead:
        se = model.get_submodule(name)
        with torch.no_grad():
            scale = se.scale_activation(se.fc2.bias.detach().clone())
        parent, _, child = name.rpartition(".")
        setattr(model.get_submodule(parent) if parent else model, child, ConstScale(scale))
    return dead


def classifier_tflite() -> Path:
    import contextlib

    import onnx2tf
    import torch

    model, _ = classifier.load_model(device="cpu")
    crops = _calibration_crops()
    folded = fold_dead_se(
        model, torch.from_numpy(np.stack([classifier.preprocess(c) for c in crops]))
    )
    print("sabit katsayıya çevrilen ölü SE blokları:", folded)
    onnx_path = classifier_onnx(model)
    work = MODELS / "classifier_tf"
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    calib = work / "calib.npy"
    images = calibration_array(crops)
    np.save(calib, images)
    _offline_sample(work, images)
    with contextlib.chdir(work):
        onnx2tf.convert(
            input_onnx_file_path=str(onnx_path),
            output_folder_path=str(work),
            output_integer_quantized_tflite=True,
            custom_input_op_name_np_data_path=[
                [
                    "image",
                    str(calib),
                    classifier.MEAN.reshape(1, 1, 1, 3),
                    classifier.STD.reshape(1, 1, 1, 3),
                ]
            ],
            non_verbose=True,
        )
    shutil.copy(work / f"classifier_{CLS_VARIANT}.tflite", CLS_TFLITE)
    shutil.copy(work / "classifier_float32.tflite", MODELS / "classifier_float32.tflite")
    return CLS_TFLITE


def letterbox(img: np.ndarray, size: int = 640) -> tuple[np.ndarray, float, int, int]:
    """Ultralytics LetterBox ile aynı: oranı koru (INTER_LINEAR), 114 gri dolgu, ortala."""
    import cv2

    h, w = img.shape[:2]
    scale = min(size / h, size / w)
    nw, nh = round(w * scale), round(h * scale)
    resized = (
        cv2.resize(img, (nw, nh), interpolation=cv2.INTER_LINEAR) if (nw, nh) != (w, h) else img
    )
    dw, dh = (size - nw) / 2, (size - nh) / 2
    left, top = round(dw - 0.1), round(dh - 0.1)
    out = np.full((size, size, 3), 114, np.uint8)
    out[top : top + nh, left : left + nw] = resized
    return out, scale, left, top


def _nms(boxes: np.ndarray, scores: np.ndarray, iou: float) -> list[int]:
    order = list(np.argsort(-scores))
    keep = []
    while order:
        i = order.pop(0)
        keep.append(i)
        x0 = np.maximum(boxes[i, 0], boxes[order, 0])
        y0 = np.maximum(boxes[i, 1], boxes[order, 1])
        x1 = np.minimum(boxes[i, 0] + boxes[i, 2], boxes[order, 0] + boxes[order, 2])
        y1 = np.minimum(boxes[i, 1] + boxes[i, 3], boxes[order, 1] + boxes[order, 3])
        inter = np.clip(x1 - x0, 0, None) * np.clip(y1 - y0, 0, None)
        union = boxes[i, 2] * boxes[i, 3] + boxes[order, 2] * boxes[order, 3] - inter
        order = [o for o, v in zip(order, inter / np.maximum(union, 1e-9), strict=True) if v <= iou]
    return keep


def decode(
    out: np.ndarray,
    scale: float,
    pad: tuple[int, int],
    conf: float = 0.4,
    iou: float = 0.7,
    size: int = 640,
) -> list[tuple[tuple[float, float, float, float], float, int]]:
    """YOLO çıktısı [4+nc, N] (merkez xywh) -> görüntüde (kutu, skor, sınıf); sınıf başına NMS.

    Kutular letterbox pikselinde ya da 0–1 normalize olabilir (ilk 200 genişlik ≤ 2 ise).
    """
    cls_scores = out[4:]
    cls = cls_scores.argmax(0)
    score = cls_scores.max(0)
    m = score >= conf
    xywh = out[:4, m].T.astype(np.float64)
    if out.shape[1] and np.all(out[2, : min(out.shape[1], 200)] <= 2.0):
        xywh *= size
    boxes = (
        np.stack(
            [
                (xywh[:, 0] - xywh[:, 2] / 2 - pad[0]) / scale,
                (xywh[:, 1] - xywh[:, 3] / 2 - pad[1]) / scale,
                xywh[:, 2] / scale,
                xywh[:, 3] / scale,
            ],
            axis=1,
        )
        if len(xywh)
        else np.zeros((0, 4))
    )
    sc, cl = score[m], cls[m]
    result = []
    for c in np.unique(cl):
        idx = np.nonzero(cl == c)[0]
        for k in _nms(boxes[idx], sc[idx], iou):
            result.append((tuple(float(v) for v in boxes[idx[k]]), float(sc[idx[k]]), int(c)))
    return sorted(result, key=lambda r: -r[1])


def _detector_calibration(n: int = 200) -> np.ndarray:
    from PIL import Image

    from vision.perception import detector

    paths = sorted((detector.YOLO_ROOT / "train" / "images").glob("*.jpg"))
    random.Random(0).shuffle(paths)
    return (
        np.stack(
            [
                letterbox(np.asarray(Image.open(p).convert("RGB")), detector.IMGSZ)[0]
                for p in paths[:n]
            ]
        ).astype(np.float32)
        / 255.0
    )


def split_outputs(path: Path, size: int) -> None:
    """ONNX dedektörün son ``Concat(kutular, skorlar)`` düğümünü kaldırır (yerinde): iki çıktı
    ``boxes`` [1, 4, N] (``size`` ile bölünmüş, 0–1) ve ``scores`` [1, nc, N].

    TFLite'ta Concat girişleri tek niceleme ölçeğini paylaşır: kutular (0–640) yüzünden ölçek
    ~2,5 olur ve bütün skorlar INT8'de 0'a yuvarlanır. Ayrı çıktılar ayrı ölçek alır.
    """
    import onnx
    from onnx import TensorProto, helper, numpy_helper

    model = onnx.load(path)
    g = model.graph
    out = g.output[0]
    concat = next(n for n in g.node if out.name in n.output)
    if concat.op_type != "Concat" or len(concat.input) != 2:
        raise ValueError(f"beklenmeyen son düğüm: {concat.op_type}")
    box_in, score_in = concat.input
    g.node.remove(concat)
    g.initializer.append(numpy_helper.from_array(np.array(size, np.float32), "kutu_boleni"))
    g.node.append(helper.make_node("Div", [box_in, "kutu_boleni"], ["boxes"]))
    g.node.append(helper.make_node("Identity", [score_in], ["scores"]))
    dims = [d.dim_value for d in out.type.tensor_type.shape.dim]
    del g.output[:]
    g.output.extend(
        [
            helper.make_tensor_value_info("boxes", TensorProto.FLOAT, [dims[0], 4, dims[2]]),
            helper.make_tensor_value_info(
                "scores", TensorProto.FLOAT, [dims[0], dims[1] - 4, dims[2]]
            ),
        ]
    )
    onnx.checker.check_model(model)
    onnx.save(model, path)


def detector_tflite() -> Path:
    """Ultralytics -> ONNX (Windows'ta çalışır), sonra onnx2tf ile INT8 TFLite.

    Ultralytics'in kendi TFLite dışa aktarımı (LiteRT) yalnız Linux/macOS'ta çalışıyor.
    """
    import contextlib

    import onnx2tf

    from vision.perception import detector, ultra

    YOLO = ultra.setup()
    onnx_path = Path(
        YOLO(str(detector.MODEL_PATH)).export(
            format="onnx", imgsz=detector.IMGSZ, opset=17, simplify=True, device="cpu"
        )
    )
    work = MODELS / "detector_tf"
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    shutil.copy(onnx_path, work / "detector.onnx")
    split_outputs(work / "detector.onnx", detector.IMGSZ)
    calib = work / "calib.npy"
    images = _detector_calibration()
    np.save(calib, images)
    _offline_sample(work, images)
    with contextlib.chdir(work):
        onnx2tf.convert(
            input_onnx_file_path=str(work / "detector.onnx"),
            output_folder_path=str(work),
            output_integer_quantized_tflite=True,
            custom_input_op_name_np_data_path=[
                [
                    "images",
                    str(calib),
                    np.zeros((1, 1, 1, 3), np.float32),
                    np.ones((1, 1, 1, 3), np.float32),
                ]
            ],
            non_verbose=True,
        )
    shutil.copy(work / f"detector_{DET_VARIANT}.tflite", DET_TFLITE)
    shutil.copy(work / "detector_float32.tflite", MODELS / "detector_float32.tflite")
    return DET_TFLITE


def stack_outputs(outputs: list[np.ndarray]) -> np.ndarray:
    """Dedektör çıktılarını [4+nc, N] biçiminde birleştirir: ayrı ``boxes`` [1, 4, N] ve
    ``scores`` [1, nc, N] (sıra ve [1, N, k] devriği fark etmez) ya da tek birleşik çıktı."""
    arrs = []
    for o in outputs:
        a = o[0]
        if a.shape[0] > a.shape[1]:  # [N, k] -> [k, N]
            a = a.T
        arrs.append(a)
    if len(arrs) == 1:
        return arrs[0]
    arrs.sort(key=lambda a: a.shape[0] != 4)  # kutular önce
    return np.concatenate(arrs)


class TfliteDetector:
    """Telefondaki Kotlin Detector ile aynı adımlar: letterbox, çalıştır, çöz, NMS."""

    def __init__(self, path: Path = DET_TFLITE, threads: int = 4) -> None:
        from ai_edge_litert.interpreter import Interpreter

        self.it = Interpreter(model_path=str(path), num_threads=threads)
        self.it.allocate_tensors()
        self.inp = self.it.get_input_details()[0]
        self.outs = [d["index"] for d in self.it.get_output_details()]
        self.size = int(self.inp["shape"][1])

    def detect(self, img: np.ndarray, conf: float = 0.4):
        x, scale, px, py = letterbox(img, self.size)
        self.it.set_tensor(self.inp["index"], (x.astype(np.float32) / 255.0)[None])
        self.it.invoke()
        y = stack_outputs([self.it.get_tensor(i) for i in self.outs])
        return decode(y, scale, (px, py), conf, size=self.size)


def head_outputs(details: list[dict]) -> list[int]:
    """Çıktı tensör indeksleri sayı, renk, yön sırasıyla; başlık boyutuna göre (14, 4, 2).

    onnx2tf çıktı adlarını yalnız ``flatc`` kuruluysa ve şema ağdan indirilebiliyorsa kopyalıyor;
    adlar güvenilmez. Boyutlar tekil olduğundan eşleme kesin (telefondaki Kotlin kodu da aynı).
    """
    from vision.schema import HEADS

    by_size = {int(d["shape"][-1]): d["index"] for d in details}
    return [by_size[len(HEADS[h])] for h in classifier.HEAD_NAMES]


class TfliteClassifier:
    def __init__(self, path: Path = CLS_TFLITE, threads: int = 1) -> None:
        from ai_edge_litert.interpreter import Interpreter

        self.it = Interpreter(model_path=str(path), num_threads=threads)
        self.it.allocate_tensors()
        self.inp = self.it.get_input_details()[0]["index"]
        self.out = head_outputs(self.it.get_output_details())

    def logits(self, crop: np.ndarray) -> list[np.ndarray]:
        x = (classifier.prepare(crop).astype(np.float32) / 255.0 - classifier.MEAN) / classifier.STD
        self.it.set_tensor(self.inp, x[None])
        self.it.invoke()
        return [self.it.get_tensor(i)[0] for i in self.out]


def tflite_backend(threads: int = 4):
    import torch

    from vision.perception import pipeline

    det = TfliteDetector(threads=threads)
    cls = TfliteClassifier(threads=threads)
    temps = tuple(torch.load(classifier.MODEL_PATH, map_location="cpu")["temps"])

    def detect(images):
        return [[b for b, _, c in det.detect(img, pipeline.DET_CONF) if c == 0] for img in images]

    def classify(crops):
        lg = [cls.logits(c) for c in crops]
        if not lg:
            return []
        heads = [torch.from_numpy(np.stack([x[k] for x in lg])) for k in range(3)]
        return [lab for lab, _ in classifier.decode(heads, temps)]

    return detect, classify


def eval_classifier_tflite(split: str = "test", path: Path = CLS_TFLITE) -> dict:
    """TFLite sınıflandırıcıyla (varsayılan INT8) test kırpıntılarında taş doğruluğu."""
    import torch
    from PIL import Image

    rows = [r for r in classifier.load_rows() if r["split"] == split]
    cls = TfliteClassifier(path, threads=4)
    heads = [[], [], []]
    for r in rows:
        lg = cls.logits(np.asarray(Image.open(DATA / "crops" / r["path"]).convert("RGB")))
        for k in range(3):
            heads[k].append(lg[k])
    logits = [torch.from_numpy(np.stack(h)) for h in heads]
    ys = torch.tensor([classifier.targets(r["label"]) for r in rows])
    ok = classifier.tile_correct(logits, ys)
    groups: dict[str, list[int]] = {}
    for i, r in enumerate(rows):
        groups.setdefault("gercek" if r["real"] else "sentetik", []).append(i)
        groups.setdefault(f"set:{r['set']}" if r["split"] == "test" else "diger", []).append(i)
    out = {"tumu": float(ok.float().mean()), "n": len(rows)}
    for g, idx in sorted(groups.items()):
        out[g] = float(ok[torch.tensor(idx)].float().mean())
    return out


def yolo_labels(image: Path, w: int, h: int) -> list:
    """``.../images/x.jpg`` için ``.../labels/x.txt`` (sınıf cx cy w h, normalize) -> piksel Box."""
    from vision.dataset import Box
    from vision.schema import DETECT_CLASSES

    txt = image.parent.parent / "labels" / (image.stem + ".txt")
    boxes = []
    for line in txt.read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        c, cx, cy, bw, bh = line.split()
        cx, cy, bw, bh = float(cx) * w, float(cy) * h, float(bw) * w, float(bh) * h
        boxes.append(Box(DETECT_CLASSES[int(c)], (cx - bw / 2, cy - bh / 2, bw, bh)))
    return boxes


def eval_detector_tflite(path: Path = DET_TFLITE, with_torch: bool = True) -> dict:
    """TFLite dedektörü (telefondaki adımlarla) ve isteğe bağlı torch modeli: test alt
    gruplarında taş sınıfı için IoU ≥ 0,5 kesinlik ve duyarlılık."""
    from PIL import Image

    from vision.perception import detector, pipeline, rackeval

    torch_detect = pipeline.torch_backend("cpu")[0] if with_torch else None
    det = TfliteDetector(path, threads=4)
    subsets = sorted(detector.YOLO_ROOT.glob("test-*.txt"))
    out = {}
    for sub in subsets:
        paths = [Path(p) for p in sub.read_text(encoding="utf-8").split()]
        counts = {
            k: [0, 0, 0] for k in ("tflite", "torch")[: 1 + with_torch]
        }  # eşleşen, gerçek, tahmin
        for p in paths:
            img = np.asarray(Image.open(p).convert("RGB"))
            gt = yolo_labels(p, img.shape[1], img.shape[0])
            preds = {"tflite": [b for b, _, c in det.detect(img, pipeline.DET_CONF) if c == 0]}
            if torch_detect is not None:
                preds["torch"] = torch_detect([img])[0]
            for k, boxes in preds.items():
                pairs, _, _ = rackeval.match(gt, [(b, None) for b in boxes])
                n_gt = sum(1 for g in gt if g.cls == "tas")
                counts[k] = [
                    counts[k][0] + len(pairs),
                    counts[k][1] + n_gt,
                    counts[k][2] + len(boxes),
                ]
        out[sub.stem.removeprefix("test-")] = {
            k: {"kesinlik": m / max(n, 1), "duyarlilik": m / max(g, 1), "taslar": g}
            for k, (m, g, n) in counts.items()
        }
    return out


def latency(
    runs: int = 50, tiles: int = 15, det_path: Path = DET_TFLITE, cls_path: Path = CLS_TFLITE
) -> dict:
    """Masaüstü CPU'da tek ve dört iş parçacığıyla: dedektör + ``tiles`` sınıflandırma (ms)."""
    from ai_edge_litert.interpreter import Interpreter

    out = {}
    for threads in (1, 4):
        det = Interpreter(model_path=str(det_path), num_threads=threads)
        det.allocate_tensors()
        d_in = det.get_input_details()[0]
        cls = Interpreter(model_path=str(cls_path), num_threads=threads)
        cls.allocate_tensors()
        c_in = cls.get_input_details()[0]
        xd = np.random.default_rng(0).random(d_in["shape"]).astype(d_in["dtype"])
        xc = np.random.default_rng(1).random(c_in["shape"]).astype(c_in["dtype"])
        times_d, times_c = [], []
        for i in range(runs + 5):
            t0 = time.perf_counter()
            det.set_tensor(d_in["index"], xd)
            det.invoke()
            t1 = time.perf_counter()
            for _ in range(tiles):
                cls.set_tensor(c_in["index"], xc)
                cls.invoke()
            t2 = time.perf_counter()
            if i >= 5:
                times_d.append((t1 - t0) * 1000)
                times_c.append((t2 - t1) * 1000)
        out[f"{threads}_is_parcacigi"] = {
            "dedektor_ms": statistics.median(times_d),
            f"siniflandirici_{tiles}_tas_ms": statistics.median(times_c),
            "toplam_ms": statistics.median(times_d) + statistics.median(times_c),
        }
    out["dedektor_giris"] = [int(v) for v in d_in["shape"]]
    out["boyut_kb"] = {
        "dedektor": det_path.stat().st_size // 1024,
        "siniflandirici": cls_path.stat().st_size // 1024,
    }
    return out


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    p.add_argument("cmd", choices=["classifier", "detector", "eval"])
    args = p.parse_args(argv)
    if args.cmd == "classifier":
        print(classifier_tflite())
    elif args.cmd == "detector":
        print(detector_tflite())
    else:
        report = {
            "siniflandirici": eval_classifier_tflite(),
            "dedektor": eval_detector_tflite(),
            "gecikme": latency(),
        }
        (MODELS / "export-eval.json").write_text(
            json.dumps(report, indent=1, ensure_ascii=False), encoding="utf-8"
        )
        print(json.dumps(report, indent=1, ensure_ascii=False))


if __name__ == "__main__":
    main()
