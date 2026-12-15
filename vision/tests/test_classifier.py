import numpy as np
import pytest

torch = pytest.importorskip("torch")
pytest.importorskip("torchvision")

from vision.perception import classifier  # noqa: E402
from vision.schema import TileLabel  # noqa: E402


def test_targets_encode_heads_with_masks():
    assert classifier.targets({"sayi": "7", "renk": "mavi", "yon": "ters"}) == (6, 1, 1)
    assert classifier.targets({"sayi": "sahte", "renk": None, "yon": None}) == (13, -1, -1)


def test_rotate_180_flips_known_orientation_only():
    img = np.arange(12, dtype=np.uint8).reshape(2, 2, 3)
    out, y = classifier.rotate180(img, (6, 1, 0))
    assert y == (6, 1, 1) and np.array_equal(out, img[::-1, ::-1])
    _, y = classifier.rotate180(img, (6, 1, -1))
    assert y == (6, 1, -1)


def test_model_outputs_three_heads():
    model = classifier.TileClassifier(pretrained=False).eval()
    x = torch.zeros(2, 3, classifier.INPUT_H, classifier.INPUT_W)
    s, r, y = model(x)
    assert s.shape == (2, 14) and r.shape == (2, 4) and y.shape == (2, 2)


def test_loss_ignores_unknown_targets():
    logits = (torch.zeros(1, 14), torch.zeros(1, 4), torch.zeros(1, 2))
    full = classifier.loss(logits, torch.tensor([[3, 1, 0]]))
    masked = classifier.loss(logits, torch.tensor([[3, -1, -1]]))
    assert full.item() == pytest.approx(np.log(14) + np.log(4) + np.log(2), rel=1e-4)
    assert masked.item() == pytest.approx(np.log(14), rel=1e-4)


def test_temperature_fit_reduces_overconfidence():
    torch.manual_seed(0)
    labels = torch.randint(0, 4, (400,))
    logits = torch.randn(400, 4) * 0.5
    logits[torch.arange(400), labels] += 1.0
    logits[:100] = logits[:100].roll(1, dims=1)  # %25 yanlış ama aşırı emin
    logits *= 8
    t = classifier.fit_temperature(logits, labels)
    assert t > 2.0


def test_decode_returns_label_and_confidences():
    logits = (
        torch.tensor([[0.0] * 13 + [9.0]]),
        torch.tensor([[9.0, 0, 0, 0]]),
        torch.tensor([[0.0, 9.0]]),
    )
    ((label, conf),) = classifier.decode(logits)
    assert label == TileLabel("sahte", None, "ters")
    assert conf["sayi"] > 0.99 and conf["yon"] > 0.99


def test_preprocess_shape_and_range():
    crop = np.full((128, 90, 3), 200, np.uint8)
    x = classifier.preprocess(crop)
    assert x.shape == (3, classifier.INPUT_H, classifier.INPUT_W) and x.dtype == np.float32
    assert -3 < x.min() <= x.max() < 3


def test_augment_keeps_shape_and_rotates_only_slightly():
    import random as _random

    img = np.zeros((96, 64, 3), np.uint8)
    img[:, 28:36] = 255  # dikey çubuk
    angles = []
    for seed in range(40):
        out = classifier._augment(img, _random.Random(seed))
        assert out.shape == img.shape and out.dtype == np.uint8
        ys, xs = np.nonzero(out[..., 0] > 128)
        if len(xs) > 50:
            angles.append(abs(np.degrees(np.arctan2(np.polyfit(ys, xs, 1)[0], 1))))
    assert angles and max(angles) < 12  # küçük açı; ±40° gerçek takımda kötüleştirdi
